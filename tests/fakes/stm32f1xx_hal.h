/* Host-side TIM3 PWM register model. It is not a substitute for the STM32 HAL. */
#ifndef TEST_STM32_HAL_H
#define TEST_STM32_HAL_H
#include <stdbool.h>
#include <stdint.h>

typedef enum { HAL_OK, HAL_ERROR } HAL_StatusTypeDef;

typedef struct {
    uint32_t compare[4];        /* CCR read/write with OCxPE enabled: preload */
    uint32_t active_compare[4]; /* effective/shadow CCR used by PWM comparison */
    uint32_t CCER;              /* CC1E..CC4E output enables */
    uint32_t SR;                /* UIF */
    uint32_t CR1;               /* CEN */
} TIM_TypeDef;

typedef struct { TIM_TypeDef *Instance; } TIM_HandleTypeDef;

extern TIM_TypeDef fake_tim3;
extern TIM_HandleTypeDef htim3;
extern bool fake_clock_enabled;

/* Call accounting and explicit failure injection for the BSP tests. */
extern int fake_pwm_starts;
extern int fake_pwm_stops;
extern unsigned fake_pwm_start_mask;
extern unsigned fake_pwm_stop_mask;
extern unsigned fake_pwm_ever_start_mask;
extern unsigned fake_pwm_ever_stop_mask;
extern uint32_t fake_pwm_start_active[4];
extern int fake_pwm_fail_start;
extern int fake_pwm_fail_stop;
extern int fake_pwm_forced_updates;
extern int fake_pwm_natural_updates;
extern int fake_pwm_updates_while_enabled;
extern bool fake_pwm_block_updates;
extern uint32_t fake_pwm_tick_ms;

#define TIM3 (&fake_tim3)
#define TIM_CHANNEL_1 0U
#define TIM_CHANNEL_2 4U
#define TIM_CHANNEL_3 8U
#define TIM_CHANNEL_4 12U

#define TIM_CCER_CC1E 0x0001U
#define TIM_CCER_CC2E 0x0010U
#define TIM_CCER_CC3E 0x0100U
#define TIM_CCER_CC4E 0x1000U
#define TIM_CCER_CCxE_MASK (TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E | TIM_CCER_CC4E)
#define TIM_FLAG_UPDATE 0x0001U
#define TIM_EVENTSOURCE_UPDATE 0x0001U
#define TIM_CR1_CEN 0x0001U

#define __HAL_RCC_TIM3_IS_CLK_ENABLED() (fake_clock_enabled)
#define __HAL_TIM_SET_COMPARE(__HANDLE__, __CHANNEL__, __VALUE__) \
    ((__HANDLE__)->Instance->compare[(__CHANNEL__) / 4U] = (__VALUE__))
#define __HAL_TIM_GET_FLAG(__HANDLE__, __FLAG__) \
    ((((__HANDLE__)->Instance->SR) & (__FLAG__)) == (__FLAG__))
#define __HAL_TIM_CLEAR_FLAG(__HANDLE__, __FLAG__) \
    ((__HANDLE__)->Instance->SR &= ~(__FLAG__))

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *handle, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *handle, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_GenerateEvent(TIM_HandleTypeDef *htim, uint32_t EventSource);
uint32_t HAL_GetTick(void);

/* Reset all fake MCU state, including htim3.Instance and the TIM3 clock. */
void fake_pwm_reset(void);
/* Simulate completed MX_TIM3_Init: all channels preloaded/active at 1500, outputs off. */
void fake_pwm_make_ready(void);
/* Simulate a natural TIM3 update event: all four preloads become effective. */
void fake_pwm_natural_update(void);
/* Clear per-test call accounting while preserving the simulated hardware state. */
void fake_pwm_clear_calls(void);
#endif
