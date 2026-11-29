/* FMDrum81 desktop port: boots the LXR firmware's engine, sequencer and preset logic
 * without hardware and renders audio in 64-frame blocks at the firmware's own rate.
 * SPDX-License-Identifier: GPL-3.0-only */
#include "stm32f7xx_hal.h"
#include "Soundengine/Soundengine.h"
#include "Soundengine/DSPAudio/mixer.h"
#include "Soundengine/Sequencer/sequencer.h"
#include "Preset/PresetManager.h"
#include "menu/menu.h"
#include "menu/copyClearTools.h"
#include "fmd_engine.h"
#include "fmd_port.h"
#include "Soundengine/DSPAudio/wavetable.h"
#include "fmd_fxbuses.h"
#include "fmd_xparams.h"

extern volatile uint32_t systick_ticks;
extern RNG_HandleTypeDef hrng;
void preset_morph_tick(void);
void menu_init(void);

#define FMD_TICK_HZ 4000.0 /* TIM14 on the LXR-02: 108 MHz / 13501 / 2 */

static double g_sampleTime;   /* engine samples rendered */
static double g_tickAcc;
static int16_t g_out1[FMD_BLOCK * 2], g_out2[FMD_BLOCK * 2];

void fmd_engine_init(const char* dataFolder)
{
    fmd_fs_set_root(dataFolder);
    hrng.state = 0x9E3779B9u; /* same random sequence after every init */
    fmd_wavetable_init();
    menu_init();
    soundengine_init();
    fmd_fxbuses_init();
    /* the LXR-02's boot path without an SD card, plus every kit slot set to the init kit */
    copyClear_clearCurrentPattern();
    for (int i = NUM_KIT_SLOTS - 1; i >= 0; i--) preset_init((uint8_t)i);
    preset_loadDefaultGlobals();
    morphParameters = mainParameters[0];
    preset_loadDrumsetRam(0, 0, 1);
    g_sampleTime = 0; g_tickAcc = 0; systick_ticks = 0;
}

static void renderBlock(void);
void fmd_engine_render(float* outMainL, float* outMainR, float* outAuxL, float* outAuxR)
{
    renderBlock();
    /* the mixer's second buffer is DAC 1 ("St1", the main outputs); the first is DAC 2 ("St2") */
    for (int i = 0; i < FMD_BLOCK; i++) {
        outMainL[i] = g_out2[2 * i] * (1.f / 32768.f);
        outMainR[i] = g_out2[2 * i + 1] * (1.f / 32768.f);
        outAuxL[i] = g_out1[2 * i] * (1.f / 32768.f);
        outAuxR[i] = g_out1[2 * i + 1] * (1.f / 32768.f);
    }
}

/* 8 stereo pairs: main, voice 1-6 direct outputs, aux (St2). outs[2k], outs[2k+1] = pair k; any may be NULL. */
void fmd_engine_render8(float** outs)
{
    renderBlock();
    const float k = 1.f / 32768.f;
    for (int p = 0; p < FMD_NUM_OUT_PAIRS; p++) {
        float* l = outs[2 * p]; float* r = outs[2 * p + 1];
        const int16_t* src = p == 0 ? g_out2 : (p == 7 ? g_out1 : fmd_fxbuses_direct(p - 1));
        for (int i = 0; i < FMD_BLOCK; i++) {
            if (l) l[i] = src[2 * i] * k;
            if (r) r[i] = src[2 * i + 1] * k;
        }
    }
}

static void renderBlock(void)
{
    /* advance the 4 kHz system tick and run the sequencer clock like the timer interrupts do */
    g_tickAcc += FMD_BLOCK * FMD_TICK_HZ / FMD_ENGINE_RATE;
    while (g_tickAcc >= 1.0) {
        g_tickAcc -= 1.0;
        systick_ticks++;
        seq_tick();
        preset_morph_tick();
    }
    memset(g_out1, 0, sizeof g_out1); memset(g_out2, 0, sizeof g_out2);
    fmd_fxbuses_beginBlock();
    mixer_calcNextSampleBlock(g_out1, g_out2);
    g_sampleTime += FMD_BLOCK;
}

void fmd_triggerVoice(int voice, int velocity, int note) { seq_triggerVoice((uint8_t)voice, (uint8_t)velocity, (uint8_t)note); }
