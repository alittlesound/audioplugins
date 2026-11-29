/* Bit-exact C versions of the Cortex-M DSP intrinsics used by the LXR firmware.
 * Semantics follow the ARMv7E-M architecture reference (QADD16, QSUB16, SSAT, PKHBT, CLZ).
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_ARM_INTRINSICS_H
#define FMD_ARM_INTRINSICS_H
#include <stdint.h>

static inline int32_t fmd_sat16(int32_t v) { return v > 32767 ? 32767 : (v < -32768 ? -32768 : v); }

/* Dual saturating 16-bit add: each halfword independently. */
static inline uint32_t __QADD16(uint32_t a, uint32_t b)
{
    int32_t lo = fmd_sat16((int32_t)(int16_t)(a & 0xFFFF) + (int32_t)(int16_t)(b & 0xFFFF));
    int32_t hi = fmd_sat16((int32_t)(int16_t)(a >> 16) + (int32_t)(int16_t)(b >> 16));
    return ((uint32_t)(uint16_t)hi << 16) | (uint32_t)(uint16_t)lo;
}
static inline uint32_t __QSUB16(uint32_t a, uint32_t b)
{
    int32_t lo = fmd_sat16((int32_t)(int16_t)(a & 0xFFFF) - (int32_t)(int16_t)(b & 0xFFFF));
    int32_t hi = fmd_sat16((int32_t)(int16_t)(a >> 16) - (int32_t)(int16_t)(b >> 16));
    return ((uint32_t)(uint16_t)hi << 16) | (uint32_t)(uint16_t)lo;
}
/* Signed saturate to n bits (1..32). Argument is converted to int32 like the asm operand. */
static inline int32_t fmd_ssat(int32_t v, int n)
{
    if (n >= 32) return v;
    const int32_t mx = (int32_t)((1u << (n - 1)) - 1u), mn = -mx - 1;
    return v > mx ? mx : (v < mn ? mn : v);
}
#define __SSAT(x, n) fmd_ssat((int32_t)(x), (n))
static inline int32_t fmd_usat(int32_t v, int n) { const int32_t mx = (int32_t)((1u << n) - 1u); return v < 0 ? 0 : (v > mx ? mx : v); }
#define __USAT(x, n) fmd_usat((int32_t)(x), (n))
/* PKHBT: bottom halfword of a, top halfword of (b << sh). Same as CMSIS __PKHBT. */
static inline uint32_t fmd_pkhbt(uint32_t a, uint32_t b, int sh) { return (a & 0xFFFFu) | ((b << sh) & 0xFFFF0000u); }
#define __PKHBT(a, b, sh) fmd_pkhbt((uint32_t)(int32_t)(a), (uint32_t)(int32_t)(b), (sh))
/* Unsigned remainder with the Cortex-M7's divide-by-zero result (UDIV gives 0, so x % 0 == x). */
static inline uint32_t fmd_umod(uint32_t a, uint32_t b) { return b ? a % b : a; }
static inline uint32_t __CLZ(uint32_t v) { return v ? (uint32_t)__builtin_clz(v) : 32u; }
#endif
