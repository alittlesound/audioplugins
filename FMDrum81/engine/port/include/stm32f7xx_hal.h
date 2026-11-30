/* FMDrum81 desktop port: replaces the STM32 HAL with portable definitions.
 * SPDX-License-Identifier: GPL-3.0-only */
#ifndef FMD_STM32_HAL_STUB_H
#define FMD_STM32_HAL_STUB_H
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "fmd_arm_intrinsics.h"

/* The firmware stores its effect delay lines as ARM half floats (__fp16, storage only). Clang has
 * __fp16 on every target; GCC only on ARM, so map it to the standard _Float16 there. */
#if defined(__GNUC__) && !defined(__clang__) && !defined(__ARM_FP16_FORMAT_IEEE)
#define __fp16 _Float16
#endif

#define __IO volatile
#define I2S_AUDIOFREQ_44K 44100U
typedef enum { HAL_OK = 0, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;
typedef enum { GPIO_PIN_RESET = 0, GPIO_PIN_SET } GPIO_PinState;
typedef struct { uint32_t dummy; } GPIO_TypeDef;
typedef struct { uint32_t dummy; } TIM_HandleTypeDef;
typedef struct { uint32_t dummy; } UART_HandleTypeDef;
typedef struct { uint32_t dummy; } SPI_HandleTypeDef;
typedef struct { uint32_t dummy; } I2S_HandleTypeDef;
static inline uint32_t HAL_GetTick(void) { return 0; }
static inline void HAL_GPIO_WritePin(GPIO_TypeDef* p, uint16_t pin, GPIO_PinState s) { (void)p; (void)pin; (void)s; }
static inline HAL_StatusTypeDef HAL_TIM_Base_Start_IT(TIM_HandleTypeDef* h) { (void)h; return HAL_OK; }
static inline HAL_StatusTypeDef HAL_TIM_Base_Start(TIM_HandleTypeDef* h) { (void)h; return HAL_OK; }
static inline HAL_StatusTypeDef HAL_TIM_Base_Stop(TIM_HandleTypeDef* h) { (void)h; return HAL_OK; }
static inline HAL_StatusTypeDef HAL_TIM_Base_Stop_IT(TIM_HandleTypeDef* h) { (void)h; return HAL_OK; }
#define __HAL_TIM_DISABLE_IT(h, it) ((void)0)
#define __HAL_TIM_ENABLE_IT(h, it) ((void)0)
#define __HAL_TIM_SetCounter(h, v) ((void)0)
#define TIM_IT_UPDATE 1u
static inline void HAL_Delay(uint32_t ms) { (void)ms; }
#define __STATIC_INLINE static inline
typedef struct { volatile uint32_t CYCCNT; } FMD_DWT_Type;
extern FMD_DWT_Type fmd_dwt;
#define DWT (&fmd_dwt)
static inline uint32_t HAL_RCC_GetHCLKFreq(void) { return 216000000u; }
typedef struct { uint32_t state; } RNG_HandleTypeDef;
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef* h); /* port: xorshift, replaces the hardware RNG */
/* Output-jack sense pins: the desktop wrapper sets IDR bits to say which outputs exist. */
typedef struct { volatile uint32_t IDR; volatile uint32_t ODR; volatile uint32_t BSRR; } FMD_GPIO_Port;
extern FMD_GPIO_Port fmd_gpiob, fmd_gpiod;
#define GPIOB ((FMD_GPIO_Port*)&fmd_gpiob)
#define GPIOD ((FMD_GPIO_Port*)&fmd_gpiod)
extern FMD_GPIO_Port fmd_gpioa, fmd_gpioc, fmd_gpioe;
#define GPIOA ((FMD_GPIO_Port*)&fmd_gpioa)
#define GPIOC ((FMD_GPIO_Port*)&fmd_gpioc)
#define GPIOE ((FMD_GPIO_Port*)&fmd_gpioe)
#define GPIO_PIN_0 0x0001u
#define GPIO_PIN_1 0x0002u
#define GPIO_PIN_2 0x0004u
#define GPIO_PIN_3 0x0008u
#define GPIO_PIN_4 0x0010u
#define GPIO_PIN_5 0x0020u
#define GPIO_PIN_6 0x0040u
#define GPIO_PIN_7 0x0080u
#define GPIO_PIN_8 0x0100u
#define GPIO_PIN_9 0x0200u
#define GPIO_PIN_10 0x0400u
#define GPIO_PIN_11 0x0800u
#define GPIO_PIN_12 0x1000u
#define GPIO_PIN_13 0x2000u
#define GPIO_PIN_14 0x4000u
#define GPIO_PIN_15 0x8000u
typedef struct { volatile uint32_t FPDSCR; } FMD_FPU_Type;
extern FMD_FPU_Type fmd_fpu;
#define FPU (&fmd_fpu)
#define FPU_FPDSCR_FZ_Msk (1u << 24)
#define __disable_irq() ((void)0)
#define __enable_irq()  ((void)0)
#define __NOP() ((void)0)
#define __DSB() ((void)0)
#endif
