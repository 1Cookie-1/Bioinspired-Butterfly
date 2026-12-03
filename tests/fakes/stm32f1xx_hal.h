/* Minimal host fake for PWM tests; no vendor HAL or MCU headers are included. */
#ifndef TEST_STM32_HAL_H
#define TEST_STM32_HAL_H
#include <stdbool.h>
#include <stdint.h>
typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;
typedef struct { uint32_t compare[4]; } TIM_TypeDef;
typedef struct { TIM_TypeDef *Instance; } TIM_HandleTypeDef;
extern TIM_TypeDef fake_tim3;
extern bool fake_clock_enabled;
#define TIM3 (&fake_tim3)
#define TIM_CHANNEL_1 0U
#define TIM_CHANNEL_2 4U
#define TIM_CHANNEL_3 8U
#define TIM_CHANNEL_4 12U
#define __HAL_RCC_TIM3_IS_CLK_ENABLED() (fake_clock_enabled)
#define __HAL_TIM_SET_COMPARE(handle, channel, value) ((handle)->Instance->compare[(channel)/4U]=(value))
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *handle, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *handle, uint32_t channel);
#endif
