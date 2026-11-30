/* FMDrum81: parameter access to the ported LXR firmware. SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_PARAMS_H
#define FMD_PARAMS_H
#ifdef __cplusplus
extern "C" {
#endif
int fmd_param_count(void);
int fmd_param_dtype(int paramNr);
int fmd_param_menuId(int paramNr);
void fmd_param_range(int paramNr, int* lo, int* hi);
int fmd_getParameter(int paramNr);
void fmd_setParameter(int paramNr, int value);
void fmd_param_text(int paramNr, char* out, int n);
void fmd_param_textFor(int paramNr, int value, char* out, int n);
#ifdef __cplusplus
}
#endif
#endif
