/* FMDrum81 desktop port: stand-ins for hardware globals. SPDX-License-Identifier: GPL-3.0-only */
#include "stm32f7xx_hal.h"
FMD_DWT_Type fmd_dwt;
FMD_GPIO_Port fmd_gpioa, fmd_gpioc, fmd_gpioe;
FMD_GPIO_Port fmd_gpiob = { GPIO_PIN_4 | GPIO_PIN_6, 0, 0 }; /* jack sense (main.h): l2 = B4, r2 = B6 */
FMD_GPIO_Port fmd_gpiod = { GPIO_PIN_6 | GPIO_PIN_7, 0, 0 };
FMD_FPU_Type fmd_fpu;
RNG_HandleTypeDef hrng = { 0x9E3779B9u };
uint32_t HAL_RNG_GetRandomNumber(RNG_HandleTypeDef* h)
{
    uint32_t x = h->state; x ^= x << 13; x ^= x >> 17; x ^= x << 5; h->state = x; return x;
}
TIM_HandleTypeDef htim2, htim14;
