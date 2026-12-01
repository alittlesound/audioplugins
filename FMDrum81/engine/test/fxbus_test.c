/* FMDrum81: checks the four FX buses, Send/Insert modes, voice sends and direct outputs.
 * The firmware keeps some voice state across init(), so each rendering runs in a fresh child
 * process and hands its output back through shared memory.
 * SPDX-License-Identifier: GPL-3.0-only */
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdlib.h>
#include <unistd.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include "fmd_api.h"
#include "fmd_xparams.h"
#include "Parameters.h"

extern const FmdApi fmd_api_0;
static const FmdApi* A = &fmd_api_0;
#define NB 1500
typedef float Buf[NB][16][64];
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static void delaySettings(int busParamBase /* -1 = FX1 */)
{
    const int f[FMD_BUS_FIELDS] = { 4, 0, 100, 0, 60, 70, 90, 80, 0, 0, 0 }; /* delay, St1, wet 100% */
    const int fx1[FMD_BUS_FIELDS] = { PAR_FX_TYPE, PAR_FX_ROUTING, PAR_FX_DRY_WET, PAR_FX_DIST_TYPE, PAR_FX_P1, PAR_FX_P2, PAR_FX_P3, PAR_FX_P4, PAR_FX_RATIO, PAR_FX_WAVE, PAR_FX_DELAY_TYPE };
    for (int i = 0; i < FMD_BUS_FIELDS; i++) A->setParam(busParamBase < 0 ? fx1[i] : busParamBase + i, f[i]);
}

/* render NB blocks after setup(); voices 1 and 4 hit every 300 blocks */
static void scenario(void (*setup)(void), int direct, Buf* dst)
{
    Buf* shared = mmap(NULL, sizeof(Buf), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    const pid_t pid = fork();
    if (pid == 0) {
        A->init("/tmp"); A->setAuxAvailable(1); A->setDirectAvailable(direct ? 0x3F : 0);
        A->setParam(PAR_AUDIO_OUT1, 0); A->setParam(PAR_AUDIO_OUT4, 0);
        A->setParam(PAR_VOL1, 30); A->setParam(PAR_VOL4, 30); /* quiet, so nothing clips and sums stay linear */
        setup();
        { /* let parameter crossfades (delay time) settle before anything plays */
            static float junk[16][64]; float* o[16]; for (int c = 0; c < 16; c++) o[c] = junk[c];
            for (int b = 0; b < 200; b++) A->renderOuts(o);
        }
        for (int b = 0; b < NB; b++) {
            if (b % 300 == 0) { A->seqTriggerVoice(0, 40, 60); A->seqTriggerVoice(3, 35, 60); }
            float* o[16]; for (int c = 0; c < 16; c++) o[c] = (*shared)[b][c];
            A->renderOuts(o);
        }
        _exit(0);
    }
    int st = 0; waitpid(pid, &st, 0);
    CHECK(WIFEXITED(st) && WEXITSTATUS(st) == 0, "render process failed");
    memcpy(dst, shared, sizeof(Buf));
    munmap(shared, sizeof(Buf));
}
static double energy(Buf* o, int ch0, int ch1)
{
    double e = 0; for (int b = 0; b < NB; b++) for (int c = ch0; c <= ch1; c++) for (int i = 0; i < 64; i++) e += (*o)[b][c][i] * (*o)[b][c][i];
    return e;
}

static void s_fx1Insert(void) { delaySettings(-1); A->setParam(PAR_AUDIO_OUT1, FMD_OUT_FX1); }
static void s_fx2Insert(void) { delaySettings(FMD_XPAR_BUS(2, 0)); A->setParam(PAR_AUDIO_OUT1, FMD_OUT_FX1 + 1); }
static void s_twoBuses(void) { delaySettings(-1); delaySettings(FMD_XPAR_BUS(3, 0)); A->setParam(PAR_AUDIO_OUT1, FMD_OUT_FX1); A->setParam(PAR_AUDIO_OUT4, FMD_OUT_FX1 + 2); }
static void s_onlyFx1(void) { delaySettings(-1); A->setParam(PAR_AUDIO_OUT1, FMD_OUT_FX1); A->setParam(PAR_VOL4, 0); }
static void s_onlyFx3(void) { delaySettings(FMD_XPAR_BUS(3, 0)); A->setParam(PAR_AUDIO_OUT4, FMD_OUT_FX1 + 2); A->setParam(PAR_VOL1, 0); }
static void s_dry(void) {}
static void s_send(void) { delaySettings(-1); A->setParam(FMD_XPAR_BUS_MODE(0), 1); A->setParam(FMD_XPAR_SEND_LEVEL(0), 127); }
static void s_sendReturn0(void) { s_send(); A->setParam(PAR_FX_DRY_WET, 0); }
static void s_sendLevel0(void) { s_send(); A->setParam(FMD_XPAR_SEND_LEVEL(0), 0); }
static void s_sendFx4(void) { delaySettings(FMD_XPAR_BUS(4, 0)); A->setParam(FMD_XPAR_BUS_MODE(3), 1); A->setParam(FMD_XPAR_SEND_LEVEL(0), 127); A->setParam(FMD_XPAR_SEND_BUS(0), 3); }
static void s_wetOnly(void) { delaySettings(-1); A->setParam(PAR_AUDIO_OUT1, FMD_OUT_FX1); A->setParam(PAR_VOL4, 0); }
static void s_sendV1(void) { s_send(); A->setParam(PAR_VOL4, 0); }
static void s_dryV1(void) { A->setParam(PAR_VOL4, 0); }

static void compSettings(int base /* -1 = FX1, else first master field */)
{
    const int f[FMD_BUS_FIELDS] = { 3, 0, 100, 0, 30, 60, 40, 90, 3, 0, 0 }; /* compressor */
    const int fx1[FMD_BUS_FIELDS] = { PAR_FX_TYPE, PAR_FX_ROUTING, PAR_FX_DRY_WET, PAR_FX_DIST_TYPE, PAR_FX_P1, PAR_FX_P2, PAR_FX_P3, PAR_FX_P4, PAR_FX_RATIO, PAR_FX_WAVE, PAR_FX_DELAY_TYPE };
    for (int i = 0; i < FMD_BUS_FIELDS; i++) A->setParam(base < 0 ? fx1[i] : base + i, f[i]);
}
static void s_masterComp(void) { compSettings(FMD_XPAR_MASTER(0)); }
static void s_fx1CompAll(void) { compSettings(-1); A->setParam(PAR_AUDIO_OUT1, FMD_OUT_FX1); A->setParam(PAR_AUDIO_OUT4, FMD_OUT_FX1); }
static void s_masterOff(void) { A->setParam(FMD_XPAR_MASTER_VOL, 0); }
static void s_masterUp(void) { A->setParam(FMD_XPAR_MASTER_VOL, 127); }

static void s_direct4(void) { A->setParam(PAR_AUDIO_OUT4, FMD_OUT_DIRECT); }
static void s_direct4Send(void) { s_direct4(); delaySettings(-1); A->setParam(FMD_XPAR_BUS_MODE(0), 1); A->setParam(FMD_XPAR_SEND_LEVEL(3), 127); }
static void s_direct4Only(void) { s_direct4(); delaySettings(-1); A->setParam(FMD_XPAR_BUS_MODE(0), 1); }
static void s_direct4MasterOff(void) { s_direct4(); A->setParam(FMD_XPAR_MASTER_VOL, 0); }

static Buf r1, r2, r3;
int main(void)
{
    /* 1. a voice inserted into FX2 sounds exactly like the same voice in FX1 with the same settings */
    scenario(s_fx1Insert, 1, &r1); scenario(s_fx2Insert, 1, &r2);
    for (int b = 0; b < NB; b++) if (memcmp(r1[b], r2[b], sizeof r1[b])) { for (int c = 0; c < 16; c++) for (int i = 0; i < 64; i++) if (r1[b][c][i] != r2[b][c][i]) { printf("first diff block %d ch %d i %d: %g %g\n", b, c, i, r1[b][c][i], r2[b][c][i]); c = 16; break; } break; }
    CHECK(memcmp(r1, r2, sizeof(Buf)) == 0, "FX2 insert differs from FX1 insert");
    scenario(s_dry, 1, &r3);
    double diff = 0; for (int b = 0; b < NB; b++) for (int i = 0; i < 64; i++) diff += fabs(r1[b][0][i] - r3[b][0][i]);
    CHECK(diff > 1, "insert delay changes nothing");

    /* 2. two delays on two buses keep separate memory: FX1 + FX3 together = each alone, summed */
    scenario(s_twoBuses, 1, &r1); scenario(s_onlyFx1, 1, &r2); scenario(s_onlyFx3, 1, &r3);
    double maxd = 0, peak = 0;
    for (int b = 0; b < NB; b++) for (int c = 0; c < 2; c++) for (int i = 0; i < 64; i++) {
        const double d = fabs(r2[b][c][i] + r3[b][c][i] - r1[b][c][i]);
        if (d > maxd) maxd = d; if (fabs(r1[b][c][i]) > peak) peak = fabs(r1[b][c][i]);
    }
    CHECK(peak < 0.99 && maxd < 2e-4, "buses not independent: diff %g (peak %g)", maxd, peak);

    /* 3. send: the voice stays dry on main and the bus adds only the effect */
    scenario(s_dry, 1, &r1); scenario(s_send, 1, &r2);
    double early = 0; for (int i = 0; i < 64; i++) early = fmax(early, fabs(r2[0][0][i] - r1[0][0][i]));
    double wet = 0; for (int b = 0; b < NB; b++) for (int i = 0; i < 64; i++) wet += pow(r2[b][0][i] - r1[b][0][i], 2);
    CHECK(early < 1e-6, "send: dry signal changed (%g)", early);
    CHECK(wet > 1e-3, "send: no effect returned");
    scenario(s_sendReturn0, 1, &r2); CHECK(memcmp(r1, r2, sizeof(Buf)) == 0, "send with return 0 changed the output");
    scenario(s_sendLevel0, 1, &r2); CHECK(memcmp(r1, r2, sizeof(Buf)) == 0, "send level 0 changed the output");
    scenario(s_sendFx4, 1, &r2); wet = 0; for (int b = 0; b < NB; b++) for (int i = 0; i < 64; i++) wet += pow(r2[b][0][i] - r1[b][0][i], 2);
    CHECK(wet > 1e-3, "send to FX4 returned nothing");

    /* send = dry + exactly the bus's 100%-wet signal */
    scenario(s_wetOnly, 1, &r1); scenario(s_sendV1, 1, &r2); scenario(s_dryV1, 1, &r3);
    maxd = 0; double we = 0;
    for (int b = 0; b < NB; b++) for (int c = 0; c < 2; c++) for (int i = 0; i < 64; i++) { maxd = fmax(maxd, fabs(r2[b][c][i] - r3[b][c][i] - r1[b][c][i])); we += r1[b][c][i] * r1[b][c][i]; }
    CHECK(we > 1e-3 && maxd < 2e-4, "send is not dry + wet (diff %g)", maxd);
    scenario(s_dry, 1, &r1);

    /* 4. own outputs: voice 4 on its stereo pair (channels 8/9) only; without that pair it plays on main */
    scenario(s_dry, 1, &r1);
    scenario(s_direct4, 1, &r2);
    CHECK(energy(&r2, 8, 9) > 1e-3, "own output of voice 4 silent");
    for (int c = 2; c <= 15; c++) if (c != 8 && c != 9) CHECK(energy(&r2, c, c) == 0, "channel %d not silent", c);
    scenario(s_direct4, 0, &r3);
    CHECK(memcmp(r1, r3, sizeof(Buf)) == 0, "own-output fallback differs from St1");
    scenario(s_direct4Send, 1, &r1); scenario(s_direct4Only, 1, &r3);
    CHECK(memcmp(r1, r3, sizeof(Buf)) == 0, "a voice on its own output still feeds its send");
    scenario(s_direct4MasterOff, 1, &r1);
    double dd = 0; for (int b = 0; b < NB; b++) for (int c = 8; c <= 9; c++) for (int i = 0; i < 64; i++) dd += fabs(r1[b][c][i] - r2[b][c][i]);
    CHECK(dd == 0, "the master fader changed a voice's own output");

    /* 6. master channel: the master compressor on the main mix = FX1's compressor with every voice inserted */
    scenario(s_masterComp, 1, &r1); scenario(s_fx1CompAll, 1, &r2);
    CHECK(memcmp(r1, r2, sizeof(Buf)) == 0, "master insert differs from the same effect on FX1");
    scenario(s_dry, 1, &r3);
    diff = 0; for (int b = 0; b < NB; b++) for (int i = 0; i < 64; i++) diff += fabs(r1[b][0][i] - r3[b][0][i]);
    CHECK(diff > 1, "master compressor changes nothing");
    /* fader down: main silent */
    scenario(s_masterOff, 1, &r1);
    CHECK(energy(&r1, 0, 1) == 0, "master fader at 0 leaves sound on main (%g)", energy(&r1, 0, 1));
    /* fader at 127: +6.2 dB (x2.05) */
    scenario(s_masterUp, 1, &r1);
    const double ratio = sqrt(energy(&r1, 0, 1) / energy(&r3, 0, 1));
    CHECK(fabs(ratio - pow(1.27, 3)) < 0.02, "master gain at 127 is x%.3f", ratio);

    /* 5. state round trip keeps FX2-FX4, modes and sends */
    A->init("/tmp");
    delaySettings(FMD_XPAR_BUS(4, 0)); A->setParam(FMD_XPAR_BUS_MODE(3), 1); A->setParam(FMD_XPAR_SEND_LEVEL(2), 77); A->setParam(FMD_XPAR_SEND_BUS(2), 3);
    A->setParam(PAR_AUDIO_OUT2, FMD_OUT_FX4); A->setParam(FMD_XPAR_MASTER_VOL, 90); A->setParam(FMD_XPAR_MASTER(0), 3);
    char t[32];
    const int n = A->stateSize(); uint8_t* buf = malloc((size_t)n); A->stateSave(buf, n);
    A->init("/tmp"); A->stateLoad(buf, n);
    CHECK(A->getParam(FMD_XPAR_BUS(4, 0)) == 4 && A->getParam(FMD_XPAR_BUS(4, FMD_BF_P4)) == 80, "bus params not restored");
    CHECK(A->getParam(FMD_XPAR_BUS_MODE(3)) == 1 && A->getParam(FMD_XPAR_SEND_LEVEL(2)) == 77 && A->getParam(FMD_XPAR_SEND_BUS(2)) == 3, "send/mode not restored");
    CHECK(A->getParam(PAR_AUDIO_OUT2) == FMD_OUT_FX4, "voice output not restored");
    CHECK(A->getParam(FMD_XPAR_MASTER_VOL) == 90 && A->getParam(FMD_XPAR_MASTER(0)) == 3, "master not restored");
    A->paramTextFor(FMD_XPAR_MASTER_VOL, 100, t, 32); CHECK(strcmp(t, "+0.0 dB") == 0, "master text %s", t);
    A->paramTextFor(PAR_AUDIO_OUT1, FMD_OUT_FX4, t, 32); CHECK(strcmp(t, "FX4") == 0, "out name %s", t);
    A->paramTextFor(FMD_XPAR_SEND_BUS(0), 2, t, 32); CHECK(strcmp(t, "FX3") == 0, "send bus name %s", t);
    int lo, hi; A->paramRange(PAR_AUDIO_OUT1, &lo, &hi); CHECK(hi == FMD_OUT_DIRECT, "out range %d", hi);
    A->paramRange(FMD_XPAR_BUS(2, FMD_BF_TYPE), &lo, &hi); CHECK(hi == 4, "fx2 type range %d", hi);
    free(buf);

    printf(fails ? "fxbus_test: %d FAILED\n" : "fxbus_test: all passed\n", fails);
    return fails != 0;
}
