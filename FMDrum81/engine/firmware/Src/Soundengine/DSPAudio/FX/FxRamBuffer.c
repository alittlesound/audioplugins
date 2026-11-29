/* MODIFIED for FMDrum81 by alittlesound, 2026-11-29: desktop-port changes marked FMD_DESKTOP; see engine/PORTING.md. */
/*
 * FxRamBuffer.c
 *
 *  Created on: 30.08.2020
 *      Author: julian
 *
 * Copyright (C) 2012-2026 Erica Synths
 * SPDX-License-Identifier: GPL-3.0-only
 *
 * This file is part of the LXR firmware. It is licensed under the GNU General
 * Public License version 3, with the additional permission and terms in
 * NOTICE.md. See LICENSE and NOTICE.md in the root of the repository.
 */


#include "Soundengine/DSPAudio/FX/FxRamBuffer.h"

#ifdef FMD_DESKTOP
__fp16 fmd_fxRam[4][FMD_FX_BUFFER_ALLOC];
__fp16* fmd_fxRamCur = fmd_fxRam[0];
#else
INDTCMZ __fp16 FX_BUFFER[FX_BUFFER_SIZE+1];
#endif

