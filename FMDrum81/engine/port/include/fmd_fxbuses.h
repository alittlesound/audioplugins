/* FMDrum81: FX buses 2-4, sends and direct outputs (see fmd_fxbuses.c). SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_FXBUSES_H
#define FMD_FXBUSES_H
#include <stdint.h>
void fmd_fxbuses_init(void);
void fmd_fxbuses_setX(int paramNr, int value);
int fmd_fxbuses_getX(int paramNr);
void fmd_fxbuses_reapply(void);
void fmd_fxbuses_setDirectAvailable(int on);
void fmd_fxbuses_beginBlock(void);
int fmd_fxbuses_route(uint8_t* dest, float panL, float panR, int16_t* data);
void fmd_fxbuses_process(int16_t* output, int16_t* output2);
const int16_t* fmd_fxbuses_direct(int v);
extern int fmd_mixVoice;
extern uint8_t fmd_xpar[];
#endif
