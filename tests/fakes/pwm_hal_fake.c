/*
 * Register-level host model for the parts of TIM3 used by bsp_pwm.c.
 * With OCxPE=1, writing compare[] only changes the preload; active_compare[]
 * changes solely on an update event (natural UEV or EGR.UG). CEN gates CNT,
 * and HAL_TIM_PWM_Stop clears CEN only after the last CCxE/CCxNE is disabled,
 * matching this repository's STM32F1 HAL __HAL_TIM_DISABLE macro.
 */
#include "stm32f1xx_hal.h"
#include <string.h>

TIM_TypeDef fake_tim3;
TIM_HandleTypeDef htim3;
bool fake_clock_enabled;

int fake_pwm_starts;
int fake_pwm_stops;
unsigned fake_pwm_start_mask;
unsigned fake_pwm_stop_mask;
unsigned fake_pwm_ever_start_mask;
unsigned fake_pwm_ever_stop_mask;
uint32_t fake_pwm_start_active[4];
int fake_pwm_fail_start = -1;
int fake_pwm_fail_stop = -1;
int fake_pwm_forced_updates;
int fake_pwm_natural_updates;
int fake_pwm_updates_while_enabled;
bool fake_pwm_block_updates;
uint32_t fake_pwm_tick_ms;

static void apply_update_event(void)
{
    for (unsigned i = 0U; i < 4U; ++i) {
        fake_tim3.active_compare[i] = fake_tim3.compare[i];
    }
    fake_tim3.SR |= TIM_FLAG_UPDATE;
    fake_tim3.CNT = 0U;
}

void fake_pwm_reset(void)
{
    memset(&fake_tim3, 0, sizeof(fake_tim3));
    memset(&htim3, 0, sizeof(htim3));
    fake_clock_enabled = false;
    fake_pwm_clear_calls();
    fake_pwm_ever_start_mask = 0U;
    fake_pwm_ever_stop_mask = 0U;
    fake_pwm_updates_while_enabled = 0;
    fake_pwm_starts = fake_pwm_stops = 0;
    fake_pwm_fail_start = fake_pwm_fail_stop = -1;
    fake_pwm_block_updates = false;
    fake_pwm_tick_ms = 0U;
}

void fake_pwm_make_ready(void)
{
    htim3.Instance = TIM3;
    fake_clock_enabled = true;
    fake_tim3.CCER = 0U;
    fake_tim3.SR = 0U;
    fake_tim3.CR1 = 0U;
    fake_tim3.CNT = 0U;
    memset(htim3.ChannelState, 0, sizeof(htim3.ChannelState));
    for (unsigned i = 0U; i < 4U; ++i) {
        fake_tim3.compare[i] = 1500U;
        fake_tim3.active_compare[i] = 1500U;
    }
}

void fake_pwm_natural_update(void)
{
    ++fake_pwm_natural_updates;
    apply_update_event();
}

void fake_pwm_advance_ms(uint32_t ms)
{
    uint64_t counts;
    uint32_t events;

    fake_pwm_tick_ms += ms;
    if (fake_pwm_block_updates || (fake_tim3.CR1 & TIM_CR1_CEN) == 0U) { return; }

    /*
     * Timer counting is not quantized to whole milliseconds: 1000 counts/ms
     * against a 3003-count period yields updates at 3.003ms, 6.006ms, ...
     * Preserve the residual CNT after each event instead of rounding the
     * period to 3 or 4 ms.
     */
    counts = (uint64_t)fake_tim3.CNT + ((uint64_t)ms * FAKE_PWM_TICKS_PER_MS);
    events = (uint32_t)(counts / FAKE_PWM_PERIOD_TICKS);
    if (events != 0U) {
        fake_pwm_natural_updates += (int)events;
        apply_update_event(); /* same preload transfer for each unobserved event */
        fake_tim3.CNT = (uint32_t)(counts % FAKE_PWM_PERIOD_TICKS);
    } else {
        fake_tim3.CNT = (uint32_t)counts;
    }
}

void fake_pwm_clear_calls(void)
{
    fake_pwm_starts = fake_pwm_stops = 0;
    fake_pwm_start_mask = fake_pwm_stop_mask = 0U;
    for (unsigned i = 0U; i < 4U; ++i) {
        fake_pwm_start_active[i] = UINT32_MAX;
    }
    fake_pwm_forced_updates = 0;
    fake_pwm_natural_updates = 0;
}

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *handle, uint32_t channel)
{
    unsigned index = channel / 4U;
    uint32_t enable;

    if (handle != &htim3 || index >= 4U) { return HAL_ERROR; }
    enable = (uint32_t)TIM_CCER_CC1E << channel;
    ++fake_pwm_starts;
    fake_pwm_start_mask |= 1U << index;
    fake_pwm_ever_start_mask |= 1U << index;
    fake_pwm_start_active[index] = UINT32_MAX;
    /* HAL_TIM_PWM_Start checks ChannelState first; this is not a CCER read. */
    if (handle->ChannelState[index] != 0U) { return HAL_ERROR; }
    if (fake_pwm_fail_start == (int)index) { return HAL_ERROR; }

    handle->ChannelState[index] = 1U;
    fake_pwm_start_active[index] = fake_tim3.active_compare[index];
    fake_tim3.CCER |= enable;
    fake_tim3.CR1 |= TIM_CR1_CEN;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *handle, uint32_t channel)
{
    unsigned index = channel / 4U;
    uint32_t enable;

    if (handle != &htim3 || index >= 4U) { return HAL_ERROR; }
    enable = (uint32_t)TIM_CCER_CC1E << channel;
    ++fake_pwm_stops;
    fake_pwm_stop_mask |= 1U << index;
    fake_pwm_ever_stop_mask |= 1U << index;
    if (fake_pwm_fail_stop == (int)index) { return HAL_ERROR; }

    fake_tim3.CCER &= ~enable;
    /* Mirror __HAL_TIM_DISABLE: CEN is cleared only when all CCxE and CCxNE are off. */
    if (((fake_tim3.CCER & TIM_CCER_CCxE_MASK) == 0U)
        && ((fake_tim3.CCER & TIM_CCER_CCxNE_MASK) == 0U)) {
        fake_tim3.CR1 &= ~TIM_CR1_CEN;
    }
    handle->ChannelState[index] = 0U;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_GenerateEvent(TIM_HandleTypeDef *htim, uint32_t EventSource)
{
    if (htim != &htim3 || EventSource != TIM_EVENTSOURCE_UPDATE) { return HAL_ERROR; }
    ++fake_pwm_forced_updates;
    /*
     * Real UG also resets CNT/reloads prescaler and transfers all four preloads.
     * Count this separately so tests fail if BSP uses UG while outputs are enabled.
     */
    if ((fake_tim3.CCER & TIM_CCER_CCxE_MASK) != 0U) {
        ++fake_pwm_updates_while_enabled;
    }
    apply_update_event();
    return HAL_OK;
}

uint32_t HAL_GetTick(void)
{
    fake_pwm_advance_ms(1U);
    return fake_pwm_tick_ms;
}
