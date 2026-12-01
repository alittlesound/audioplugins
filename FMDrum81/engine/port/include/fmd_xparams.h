/* FMDrum81 additions to the LXR parameter set: three more FX buses (FX2-FX4), a Send/Insert mode
 * for every bus, one send per voice, and direct voice outputs.
 * These numbers continue after the firmware's own NUM_PARAMS, so the plugin can treat them like any
 * other parameter. FX1 is the firmware's own bus and keeps its PAR_FX_* parameters (kits, morph and
 * parameter locks work on it as on the hardware).
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_XPARAMS_H
#define FMD_XPARAMS_H

#define FMD_NUM_BUSES 4  /* FX1-FX4; the master effect is a fifth instance (index 4) */
#define FMD_BUS_FIELDS 11 /* same order as the firmware's PAR_FX_TYPE .. PAR_FX_DELAY_TYPE, without reverb type */

/* fields of one bus */
enum {
    FMD_BF_TYPE, FMD_BF_ROUTING, FMD_BF_DRY_WET, FMD_BF_DIST_TYPE,
    FMD_BF_P1, FMD_BF_P2, FMD_BF_P3, FMD_BF_P4,
    FMD_BF_RATIO, FMD_BF_WAVE, FMD_BF_DELAY_TYPE
};

#define FMD_XPAR_BASE 320
/* bus fx (2..4 = FX2..FX4), field f */
#define FMD_XPAR_BUS(fx, f) (FMD_XPAR_BASE + ((fx) - 2) * FMD_BUS_FIELDS + (f))
#define FMD_XPAR_BUS_MODE(b) (FMD_XPAR_BASE + 3 * FMD_BUS_FIELDS + (b))      /* b 0..3: 0 insert, 1 send */
#define FMD_XPAR_SEND_LEVEL(v) (FMD_XPAR_BASE + 3 * FMD_BUS_FIELDS + 4 + (v)) /* v 0..5: 0..127 */
#define FMD_XPAR_SEND_BUS(v) (FMD_XPAR_BASE + 3 * FMD_BUS_FIELDS + 10 + (v))  /* v 0..5: 0..3 = FX1..FX4 */
/* master channel: an insert-only effect on the main outputs (same fields; routing unused), then the master fader */
#define FMD_XPAR_MASTER(f) (FMD_XPAR_BASE + 3 * FMD_BUS_FIELDS + 16 + (f))
#define FMD_XPAR_MASTER_VOL (FMD_XPAR_BASE + 4 * FMD_BUS_FIELDS + 16) /* 0..127, 100 = 0 dB */
#define FMD_MASTER_VOL_DEFAULT 100
#define FMD_XPAR_COUNT (4 * FMD_BUS_FIELDS + 17)
#define FMD_XPAR_END (FMD_XPAR_BASE + FMD_XPAR_COUNT)

/* voice outputs: the firmware's 0-5 (St1, St2, L1, R1, L2, R2), then */
#define FMD_OUT_FX1 6 /* the firmware's "FX" */
#define FMD_OUT_FX4 9
#define FMD_OUT_DIRECT 10 /* the voice's own stereo output (plugin outputs 3/4 ... 13/14) */

#define FMD_NUM_OUT_CHANS 16 /* main L/R, voice 1-6 direct (a stereo pair each), aux L/R (the firmware's St2) */

#endif
