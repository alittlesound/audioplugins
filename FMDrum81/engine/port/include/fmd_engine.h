/* FMDrum81 engine API. SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_ENGINE_H
#define FMD_ENGINE_H
#ifdef __cplusplus
extern "C" {
#endif
#define FMD_BLOCK 64
#define FMD_ENGINE_RATE 44140.0 /* REAL_FS in the firmware */
void fmd_engine_init(const char* dataFolder);
void fmd_engine_render(float* outMainL, float* outMainR, float* outAuxL, float* outAuxR);
void fmd_engine_renderOuts(float** outs);
void fmd_triggerVoice(int voice, int velocity, int note);
#ifdef __cplusplus
}
#endif
#endif
