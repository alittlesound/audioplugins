/* FMDrum81 desktop port: functions the plugin uses to talk to the ported firmware.
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_PORT_H
#define FMD_PORT_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void fmd_setFader(int idx, float linear01);
int fmd_popMidiOut(uint8_t* status, uint8_t* d1, uint8_t* d2);
#ifdef __cplusplus
}
#endif
#endif
