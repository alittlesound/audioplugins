/* FMDrum81: four FX buses, Send/Insert modes, one send per voice and direct voice outputs.
 * FX1 is the firmware's own bus (the global fxBus); FX2-FX4 are further instances of the same
 * effects. The processing below is the firmware's FxBus_process()/FxBus_updateParameter()
 * (Src/Soundengine/FxBus.c, Copyright (C) 2012-2026 Erica Synths, GPL-3.0-only), changed to work on
 * any bus. Each bus has its own delay memory (see FxRamBuffer.h).
 * SPDX-License-Identifier: GPL-3.0-only */
#include <string.h>
#include "stm32f7xx_hal.h"
#include "Soundengine/FxBus.h"
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/DSPAudio/FX/FxRamBuffer.h"
#include "fmd_xparams.h"
#include "fmd_fxbuses.h"

uint8_t mixer_checkOutJackAvailable(uint8_t dest);

static FxBus g_extra[FMD_NUM_BUSES]; /* FX2-FX4, then the master effect */
#define MASTER 4
uint8_t fmd_xpar[FMD_XPAR_COUNT];
static int16_t g_busIn[FMD_NUM_BUSES][OUTPUT_DMA_SIZE * 2];
static int16_t g_direct[6][OUTPUT_DMA_SIZE]; /* mono, after the voice fader, before pan */
static int g_directAvailable; /* bit v: voice v's direct output is connected */
int fmd_mixVoice; /* set by the mixer before it hands a voice's block to the outputs */

static FxBus* bus(int b) { return b == 0 ? &fxBus : &g_extra[b - 1]; }
static int busMode(int b) { return fmd_xpar[FMD_XPAR_BUS_MODE(b) - FMD_XPAR_BASE]; }
static float g_masterGain = 1.f; /* current (smoothed) master gain */
float fmd_masterPeak[2];
static float masterTarget(void)
{
    const float v = fmd_xpar[FMD_XPAR_MASTER_VOL - FMD_XPAR_BASE] / (float)FMD_MASTER_VOL_DEFAULT;
    return v * v * v; /* 60*log10(v) dB: 100 = 0 dB, 127 = +6.2 dB */
}

/* ---------------------------------------------------------------- parameters */
static void updateParameter(FxBus* fb)
{
    switch (fb->fxType) {
    case FX_DISTORTION:
        Distortion_setDrive(&fb->distortion, fb->parameter[0]);
        Distortion_setParam1(&fb->distortion, fb->parameter[1]);
        Distortion_setParam2(&fb->distortion, fb->parameter[2]);
        Distortion_setParam3(&fb->distortion, fb->parameter[3]);
        break;
    case FX_RING:
        Ringmod_setFreq(&fb->ringmod, fb->parameter[0]);
        break;
    case FX_COMPRESSOR:
        Compressor_setAttack(&fb->compressor, fb->parameter[0]);
        Compressor_setRelease(&fb->compressor, fb->parameter[1]);
        Compressor_setTreshold(&fb->compressor, fb->parameter[2]);
        Compressor_setGain(&fb->compressor, fb->parameter[3]);
        break;
    case FX_DELAY:
        Delay_setRange(&fb->delay, fb->parameter[1]);
        Delay_setDelayTime(&fb->delay, fb->parameter[0]);
        Delay_setFilter(&fb->delay, fb->parameter[2]);
        Delay_setFeedback(&fb->delay, fb->parameter[3]);
        break;
    default: break;
    }
}

/* the same conversions the firmware's MIDI parser applies to the PAR_FX_* values (CC2_FX_*) */
static void applyField(int b, int f, int v)
{
    FxBus* fb = bus(b);
    switch (f) {
    case FMD_BF_TYPE: fb->fxType = (uint8_t)v; updateParameter(fb); break;
    case FMD_BF_ROUTING: fb->audioRouting = (uint8_t)v; break;
    case FMD_BF_DRY_WET: fb->dryWet = v / 100.f; break;
    case FMD_BF_DIST_TYPE: fb->distortion.distortionType = (uint8_t)v; break;
    case FMD_BF_P1: case FMD_BF_P2: case FMD_BF_P3: case FMD_BF_P4:
        fb->parameter[f - FMD_BF_P1] = v / 127.f; updateParameter(fb); break;
    case FMD_BF_RATIO: Compressor_setRatio(&fb->compressor, (uint8_t)v); break;
    case FMD_BF_WAVE: Ringmod_setWave(&fb->ringmod, (uint8_t)v); break;
    case FMD_BF_DELAY_TYPE: fb->delay.delayType = (uint8_t)v; break;
    default: break;
    }
}

void fmd_fxbuses_setX(int paramNr, int value)
{
    const int i = paramNr - FMD_XPAR_BASE;
    if (i < 0 || i >= FMD_XPAR_COUNT) return;
    fmd_xpar[i] = (uint8_t)value;
    if (i < 3 * FMD_BUS_FIELDS) applyField(1 + i / FMD_BUS_FIELDS, i % FMD_BUS_FIELDS, value);
    else if (paramNr >= FMD_XPAR_MASTER(0) && paramNr < FMD_XPAR_MASTER(FMD_BUS_FIELDS)) applyField(MASTER, paramNr - FMD_XPAR_MASTER(0), value);
}
int fmd_fxbuses_getX(int paramNr)
{
    const int i = paramNr - FMD_XPAR_BASE;
    return (i < 0 || i >= FMD_XPAR_COUNT) ? 0 : fmd_xpar[i];
}
void fmd_fxbuses_reapply(void)
{
    for (int i = 0; i < 3 * FMD_BUS_FIELDS; i++) applyField(1 + i / FMD_BUS_FIELDS, i % FMD_BUS_FIELDS, fmd_xpar[i]);
    for (int f = 0; f < FMD_BUS_FIELDS; f++) applyField(MASTER, f, fmd_xpar[FMD_XPAR_MASTER(f) - FMD_XPAR_BASE]);
}

void fmd_fxbuses_init(void)
{
    memset(fmd_fxRam, 0, sizeof fmd_fxRam); /* no old delay echoes after a reset or a project load */
    for (int b = 1; b <= MASTER; b++) {
        FxBus* fb = bus(b);
        memset(fb, 0, sizeof *fb);
        fb->fxType = FX_OFF;
        fb->delay.delayType = DELAY_NORMAL;
        Distortion_init(&fb->distortion);
        Ringmod_init(&fb->ringmod);
        Compressor_init(&fb->compressor);
        Delay_init(&fb->delay);
    }
    memset(fmd_xpar, 0, sizeof fmd_xpar);
    /* FX2-FX4 start like the firmware's init kit sets FX1: dry/wet 0 and mid-range effect controls */
    for (int b = 1; b < FMD_NUM_BUSES; b++)
        for (int f = FMD_BF_P1; f <= FMD_BF_P4; f++) fmd_xpar[(b - 1) * FMD_BUS_FIELDS + f] = 64;
    for (int v = 0; v < 6; v++) fmd_xpar[FMD_XPAR_SEND_BUS(v) - FMD_XPAR_BASE] = 0;
    /* master: effect off, Dry/wet full (only matters once an effect is chosen), fader at 0 dB */
    for (int f = FMD_BF_P1; f <= FMD_BF_P4; f++) fmd_xpar[FMD_XPAR_MASTER(f) - FMD_XPAR_BASE] = 64;
    fmd_xpar[FMD_XPAR_MASTER(FMD_BF_DRY_WET) - FMD_XPAR_BASE] = 100;
    fmd_xpar[FMD_XPAR_MASTER_VOL - FMD_XPAR_BASE] = FMD_MASTER_VOL_DEFAULT;
    g_masterGain = 1.f;
    fmd_fxbuses_reapply();
}

void fmd_fxbuses_setDirectAvailable(int on) { g_directAvailable = on; }

/* ---------------------------------------------------------------- mixing */
void fmd_fxbuses_beginBlock(void)
{
    memset(g_busIn, 0, sizeof g_busIn);
    memset(g_direct, 0, sizeof g_direct);
}

static void addPanned(int16_t* dst, const int16_t* data, float panL, float panR, float gain)
{
    for (int i = 0; i < OUTPUT_DMA_SIZE; i++) {
        const int32_t y = *((int32_t*)dst);
        const int32_t x = __PKHBT((int16_t)(data[i] * panL * gain), (int16_t)(data[i] * panR * gain), 16);
        *((int32_t*)dst) = __QADD16(x, y);
        dst += 2;
    }
}

/* Called by the mixer for each voice block (fmd_mixVoice says which). Adds the voice's send and
 * takes care of the FX1-FX4 and direct destinations; returns 0 when the firmware's own output code
 * should handle *dest (possibly changed to St1). */
int fmd_fxbuses_route(uint8_t* dest, float panL, float panR, int16_t* data)
{
    const int v = fmd_mixVoice;
    /* a voice on its own output stays out of the buses and the main mix altogether */
    if (*dest == FMD_OUT_DIRECT && v >= 0 && v < 6 && ((g_directAvailable >> v) & 1)) {
        for (int i = 0; i < OUTPUT_DMA_SIZE; i++) g_direct[v][i] = __QADD16(g_direct[v][i], data[i]) & 0xFFFF;
        return 1;
    }
    if (*dest != FMD_OUT_DIRECT && v >= 0 && v < 6) {
        const int level = fmd_xpar[FMD_XPAR_SEND_LEVEL(v) - FMD_XPAR_BASE];
        const int sb = fmd_xpar[FMD_XPAR_SEND_BUS(v) - FMD_XPAR_BASE] & 3;
        if (level) addPanned(g_busIn[sb], data, panL, panR, level / 127.f);
    }
    if (*dest >= FMD_OUT_FX1 && *dest <= FMD_OUT_FX4) {
        /* the firmware's own FX routing, into the chosen bus (identical for FX1) */
        int16_t* fx = g_busIn[*dest - FMD_OUT_FX1];
        for (int i = 0; i < OUTPUT_DMA_SIZE; i++) {
            const int32_t y = *((int32_t*)fx);
            const int32_t x = __PKHBT((int16_t)(data[i] * panL), (int16_t)(data[i] * panR), 16);
            *((int32_t*)fx) = __QADD16(x, y);
            fx += 2;
        }
        return 1;
    }
    if (*dest == FMD_OUT_DIRECT) {
        *dest = MIXER_ROUTING_DAC1_STEREO; /* its output is not connected in this host: play on the main outputs */
    }
    if (*dest > FMD_OUT_DIRECT) *dest = MIXER_ROUTING_DAC1_STEREO;
    return 0;
}

/* FxBus_process() for any bus, with the dry/wet amount passed in */
static void processBus(FxBus* fb, int16_t* fxBuffer, int16_t* outL, int16_t* outR, int16_t* outL2, int16_t* outR2, uint32_t size, float dryWet)
{
    int16_t* out;
    int16_t* out2 = NULL;
    const uint8_t routing = mixer_checkOutJackAvailable(fb->audioRouting > MIXER_ROUTING_DAC2_R ? 0 : fb->audioRouting);
    const uint8_t channels = routing < MIXER_ROUTING_DAC1_L ? 2 : 1;
    switch (routing) {
    default:
    case MIXER_ROUTING_DAC1_STEREO: out = outL2; out2 = outR2; break;
    case MIXER_ROUTING_DAC2_STEREO: out = outL; out2 = outR; break;
    case MIXER_ROUTING_DAC1_L: out = outL2; break;
    case MIXER_ROUTING_DAC1_R: out = outR2; break;
    case MIXER_ROUTING_DAC2_L: out = outL; break;
    case MIXER_ROUTING_DAC2_R: out = outR; break;
    }
    switch (fb->fxType) {
    default:
    case FX_OFF:
        if (channels == 2) {
            int32_t* stereoIn = (int32_t*)fxBuffer;
            int32_t* stereoOut = (int32_t*)out;
            for (uint8_t i = 0; i < size; i++) { *stereoOut = __QADD16(*stereoOut, *stereoIn); stereoOut++; stereoIn++; }
        } else {
            int32_t* in = (int32_t*)fxBuffer;
            for (uint8_t i = 0; i < size; i++) { *out = __QADD16(*out, *in); out += 2; in++; }
        }
        break;
    case FX_DISTORTION: Distortion_process(&fb->distortion, fxBuffer, out, out2, size, channels, dryWet); break;
    case FX_RING: Ringmod_process(&fb->ringmod, fxBuffer, out, out2, size, channels, dryWet); break;
    case FX_COMPRESSOR: Compressor_process(&fb->compressor, fxBuffer, out, out2, size, channels, dryWet); break;
    case FX_DELAY:
        if (fb->delay.delayType == DELAY_NORMAL) Delay_process(&fb->delay, fxBuffer, out, out2, size, channels, dryWet);
        else Delay_processPingPong(&fb->delay, fxBuffer, out, out2, size, channels, dryWet);
        break;
    }
}

static int16_t sat16(int32_t v) { return (int16_t)(v > 32767 ? 32767 : (v < -32768 ? -32768 : v)); }

void fmd_fxbuses_process(int16_t* output, int16_t* output2)
{
    for (int b = 0; b < FMD_NUM_BUSES; b++) {
        FxBus* fb = bus(b);
        fmd_fxRamCur = fmd_fxRam[b]; /* this bus's delay memory */
        if (!busMode(b)) {
            /* insert: exactly the firmware's bus */
            processBus(fb, g_busIn[b], &output[0], &output[1], &output2[0], &output2[1], OUTPUT_DMA_SIZE, fb->dryWet);
        } else {
            /* send: only the effect comes back, at the Return level (the Dry/wet control) */
            if (fb->fxType == FX_OFF) continue;
            int16_t t1[OUTPUT_DMA_SIZE * 2], t2[OUTPUT_DMA_SIZE * 2];
            memset(t1, 0, sizeof t1); memset(t2, 0, sizeof t2);
            processBus(fb, g_busIn[b], &t1[0], &t1[1], &t2[0], &t2[1], OUTPUT_DMA_SIZE, 1.f);
            const float ret = fb->dryWet;
            for (int i = 0; i < OUTPUT_DMA_SIZE * 2; i++) {
                output[i] = sat16(output[i] + (int32_t)(t1[i] * ret));
                output2[i] = sat16(output2[i] + (int32_t)(t2[i] * ret));
            }
        }
    }
    /* master channel on the main pair (output2 = DAC 1): insert effect, then the master fader */
    {
        FxBus* fb = bus(MASTER);
        int16_t in[OUTPUT_DMA_SIZE * 2];
        memcpy(in, output2, sizeof in);
        memset(output2, 0, sizeof in);
        fb->audioRouting = MIXER_ROUTING_DAC1_STEREO;
        fmd_fxRamCur = fmd_fxRam[MASTER];
        int16_t scratch[OUTPUT_DMA_SIZE * 2]; /* the other pair; the master effect never writes it */
        processBus(fb, in, &scratch[0], &scratch[1], &output2[0], &output2[1], OUTPUT_DMA_SIZE, fb->dryWet);
        const float target = masterTarget();
        const float step = (target - g_masterGain) / OUTPUT_DMA_SIZE;
        for (int i = 0; i < OUTPUT_DMA_SIZE; i++) {
            g_masterGain += step;
            for (int c = 0; c < 2; c++) {
                const int32_t v = (int32_t)(output2[2 * i + c] * g_masterGain);
                output2[2 * i + c] = sat16(v);
                const float a = (float)(v < 0 ? -v : v) / 32768.f;
                if (a > fmd_masterPeak[c]) fmd_masterPeak[c] = a > 1.f ? 1.f : a;
            }
        }
        g_masterGain = target;
    }
    fmd_fxRamCur = fmd_fxRam[0];
}

const int16_t* fmd_fxbuses_direct(int v) { return g_direct[v]; }
