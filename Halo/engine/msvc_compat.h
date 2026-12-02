// Windows (MSVC) port: the engine sources use GCC's __attribute__ for inlining hints, the weak declarations in
// mpc/engine.h and section placement on the hardware. MSVC has no __attribute__; none of these changes what the
// code computes, so with MSVC they are dropped. Force-included (/FI) by CMakeLists.txt and the Windows tests.
#pragma once
#if defined(_MSC_VER) && !defined(__clang__)
#define __attribute__(x)
#endif
