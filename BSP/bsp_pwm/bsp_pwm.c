/**
 * @file    bsp_pwm.c
 * @brief   PWM 板级接口实现：封装 TIM3 HAL PWM。
 */
#include "bsp_pwm.h"
#include "hardware_config.h"
#include "tim.h"   /* CubeMX 生成的 TIM3 句柄 htim3 */
#include <stdbool.h>

/* 通道编号 -> HAL 通道宏 的映射 */
static const uint32_t s_tim_channel[BSP_PWM_CH_COUNT] = {
    TIM_CHANNEL_1, TIM_CHANNEL_2, TIM_CHANNEL_3, TIM_CHANNEL_4
};

/*
 * 其他通道仍运行时，只能等待 TIM3 的下一次自然更新事件把 CCR 预装载值
 * 复制到有效寄存器。等待两个标称 PWM 周期再多 1 ms 作为故障超时。
 */
#define PWM_UPDATE_TIMEOUT_MS \
    (2U * (((HW_PWM_TIM_PERIOD + 1U) * HW_PWM_TIM_TICK_US + 999U) / 1000U) + 1U)
#define PWM_CHANNEL_MASK_ALL \
    ((1UL << (unsigned)BSP_PWM_CH_COUNT) - 1UL)

/* 异步启动批次只由主循环推进；bit 顺序与 Bsp_Pwm_Channel_e 相同。 */
static uint32_t s_pending_start_mask;
static uint32_t s_pending_start_ms;

/* 不访问尚未由 CubeMX 初始化/开启时钟的寄存器。 */
static bool timer_ready(void)
{
    return htim3.Instance == TIM3 && __HAL_RCC_TIM3_IS_CLK_ENABLED();
}

static bool channel_valid(Bsp_Pwm_Channel_e channel)
{
    return (unsigned)channel < BSP_PWM_CH_COUNT;
}

static uint32_t channel_enable_mask(uint32_t hal_channel)
{
    return (uint32_t)TIM_CCER_CC1E << (hal_channel & 0x1FU);
}

static bool channel_output_enabled(uint32_t hal_channel)
{
    return (htim3.Instance->CCER & channel_enable_mask(hal_channel)) != 0U;
}

static bool any_output_enabled(void)
{
    return (htim3.Instance->CCER & TIM_CCER_CCxE_MASK) != 0U;
}

/*
 * 只有确认所有通道输出都已禁用后才可调用。UG 会立即把四路 CCR 预装载值
 * 复制到有效寄存器、重装预分频并复位计数器；任何通道仍在输出时调用都会
 * 改变该通道的相位和当前周期。这里不把它作为单通道提交手段。
 */
static ErrorCode_e commit_preload_with_outputs_disabled(void)
{
    if (HAL_TIM_GenerateEvent(&htim3, TIM_EVENTSOURCE_UPDATE) != HAL_OK) {
        return ERR_HW_FAULT;
    }
    __HAL_TIM_CLEAR_FLAG(&htim3, TIM_FLAG_UPDATE);
    return ERR_OK;
}

/*
 * 其他通道运行时，等待自然更新事件；只观察 UIF，不写 EGR，不影响其他通道
 * 的计数或相位。TIM3 更新中断未启用，BSP 是该标志的使用者。
 */
static ErrorCode_e commit_preload_on_running_timer(void)
{
    uint32_t started_ms = HAL_GetTick();

    __HAL_TIM_CLEAR_FLAG(&htim3, TIM_FLAG_UPDATE);
    while (__HAL_TIM_GET_FLAG(&htim3, TIM_FLAG_UPDATE) == 0U) {
        if ((HAL_GetTick() - started_ms) >= PWM_UPDATE_TIMEOUT_MS) {
            return ERR_TIMEOUT;
        }
    }
    return ERR_OK;
}

static uint32_t pending_start_needed(uint32_t channel_mask)
{
    uint32_t needed = 0U;

    for (uint32_t i = 0U; i < BSP_PWM_CH_COUNT; ++i) {
        if ((channel_mask & BSP_PWM_CHANNEL_MASK(i)) != 0U
            && !channel_output_enabled(s_tim_channel[i])) {
            needed |= BSP_PWM_CHANNEL_MASK(i);
        }
    }
    return needed;
}

static ErrorCode_e start_channels_now(uint32_t channel_mask)
{
    for (uint32_t i = 0U; i < BSP_PWM_CH_COUNT; ++i) {
        if ((channel_mask & BSP_PWM_CHANNEL_MASK(i)) == 0U) { continue; }
        if (HAL_TIM_PWM_Start(&htim3, s_tim_channel[i]) != HAL_OK) {
            for (uint32_t j = 0U; j < BSP_PWM_CH_COUNT; ++j) {
                if ((channel_mask & BSP_PWM_CHANNEL_MASK(j)) != 0U) {
                    (void)HAL_TIM_PWM_Stop(&htim3, s_tim_channel[j]);
                    __HAL_TIM_SET_COMPARE(&htim3, s_tim_channel[j], 0U);
                }
            }
            if (!any_output_enabled()) {
                (void)commit_preload_with_outputs_disabled();
            }
            return ERR_HW_FAULT;
        }
    }
    return ERR_OK;
}

ErrorCode_e BSP_Pwm_Init(void)
{
    /* CubeMX 已配置 TIM3；此处确保通道处于停止状态（安全） */
    return BSP_Pwm_Stop();
}

ErrorCode_e BSP_Pwm_StartChannel(Bsp_Pwm_Channel_e channel)
{
    uint32_t hal_channel;
    ErrorCode_e result;

    if (!channel_valid(channel)) { return ERR_INVALID_PARAM; }
    if (!timer_ready()) { return ERR_INVALID_STATE; }
    s_pending_start_mask = 0U; /* 同步接口与异步批次不能混用。 */

    hal_channel = s_tim_channel[channel];
    /* 启动是幂等的：已经输出的通道保持不变，不能让 HAL 的 BUSY 错误触发回退。 */
    if (channel_output_enabled(hal_channel)) { return ERR_OK; }

    /*
     * OCxPE 已开启，单独写 CCR 只会改变预装载值。必须在 CCxE 置位前把该值
     * 变成有效值，否则启动后的首周期会沿用旧有效值。
     */
    if (any_output_enabled()) {
        result = commit_preload_on_running_timer();
        if (result != ERR_OK) { return result; }
    } else {
        result = commit_preload_with_outputs_disabled();
        if (result != ERR_OK) { return result; }
    }

    if (HAL_TIM_PWM_Start(&htim3, hal_channel) != HAL_OK) {
        /* 启动失败时只回退本通道；若已无活动输出，再把预装载零提交为有效零。 */
        (void)HAL_TIM_PWM_Stop(&htim3, hal_channel);
        __HAL_TIM_SET_COMPARE(&htim3, hal_channel, 0U);
        if (!any_output_enabled()) {
            (void)commit_preload_with_outputs_disabled();
        }
        return ERR_HW_FAULT;
    }
    return ERR_OK;
}

ErrorCode_e BSP_Pwm_TryStartChannels(uint32_t channel_mask)
{
    uint32_t needed;
    ErrorCode_e result;

    if (channel_mask == 0U || (channel_mask & ~PWM_CHANNEL_MASK_ALL) != 0U) {
        return ERR_INVALID_PARAM;
    }
    if (!timer_ready()) { return ERR_INVALID_STATE; }

    needed = pending_start_needed(channel_mask);
    if (needed == 0U) { return ERR_OK; }
    if (s_pending_start_mask != 0U) {
        if (s_pending_start_mask != needed) { return ERR_BUSY; }
        /*
         * 单路 Stop 可能关掉最后的活动输出，TIM3 的 CEN 已被 HAL 清零，
         * 不再有自然更新。只在确认所有活动输出均已禁用时，用 UG 提交
         * 幸存通道的预装载并续启；活动输出仍在时绝不走此分支。
         */
        if (!any_output_enabled()) {
            if ((HAL_GetTick() - s_pending_start_ms) >= PWM_UPDATE_TIMEOUT_MS) {
                s_pending_start_mask = 0U;
                return ERR_TIMEOUT;
            }
            s_pending_start_mask = 0U;
            result = commit_preload_with_outputs_disabled();
            if (result != ERR_OK) { return result; }
            return start_channels_now(needed);
        }
        if (__HAL_TIM_GET_FLAG(&htim3, TIM_FLAG_UPDATE) != 0U) {
            s_pending_start_mask = 0U;
            return start_channels_now(needed);
        }
        if ((HAL_GetTick() - s_pending_start_ms) >= PWM_UPDATE_TIMEOUT_MS) {
            s_pending_start_mask = 0U;
            return ERR_TIMEOUT;
        }
        return ERR_BUSY;
    }

    if (!any_output_enabled()) {
        result = commit_preload_with_outputs_disabled();
        if (result != ERR_OK) { return result; }
        return start_channels_now(needed);
    }

    /* 其他输出活动：从此刻起等下一次自然更新，立即返回主循环。 */
    __HAL_TIM_CLEAR_FLAG(&htim3, TIM_FLAG_UPDATE);
    s_pending_start_mask = needed;
    s_pending_start_ms = HAL_GetTick();
    return ERR_BUSY;
}

uint32_t BSP_Pwm_GetPendingStartMask(void)
{
    return s_pending_start_mask;
}

ErrorCode_e BSP_Pwm_StopChannel(Bsp_Pwm_Channel_e channel)
{
    uint32_t hal_channel;
    ErrorCode_e result = ERR_OK;

    if (!channel_valid(channel)) { return ERR_INVALID_PARAM; }
    if (!timer_ready()) { return ERR_INVALID_STATE; }

    /* 单路 Stop 只取消本通道的待启动位，其他通道的已接受请求必须保留。 */
    s_pending_start_mask &= ~BSP_PWM_CHANNEL_MASK(channel);
    hal_channel = s_tim_channel[channel];
    if (HAL_TIM_PWM_Stop(&htim3, hal_channel) != HAL_OK) {
        /*
         * HAL 未能确认通道关闭，不能假定 CCxE 已清除。只撤销下一次预装载值，
         * 返回错误供上层重试；下一次启动仍会先同步预装载值再使能。
         */
        __HAL_TIM_SET_COMPARE(&htim3, hal_channel, 0U);
        return ERR_HW_FAULT;
    }

    /*
     * 输出已禁用。其他通道仍运行时，让正在计数的 TIM3 在下一次自然更新时
     * 把零复制到有效值；不要在这里触发 UG。最后一路停止后 CEN 已清零，
     * 不会再有自然更新事件，此时所有输出均已禁用，才安全地立即提交。
     */
    __HAL_TIM_SET_COMPARE(&htim3, hal_channel, 0U);
    if (!any_output_enabled()) {
        result = commit_preload_with_outputs_disabled();
    }
    return result;
}

ErrorCode_e BSP_Pwm_Start(void)
{
    if (!timer_ready()) { return ERR_INVALID_STATE; }
    for (uint32_t i = 0; i < BSP_PWM_CH_COUNT; ++i) {
        if (BSP_Pwm_StartChannel((Bsp_Pwm_Channel_e)i) != ERR_OK) {
            (void)BSP_Pwm_Stop(); /* 部分启动失败也尝试关闭所有通道 */
            return ERR_HW_FAULT;
        }
    }
    return ERR_OK;
}

ErrorCode_e BSP_Pwm_Stop(void)
{
    ErrorCode_e result = ERR_OK;
    if (!timer_ready()) { return ERR_INVALID_STATE; }
    for (uint32_t i = 0; i < BSP_PWM_CH_COUNT; ++i) {
        if (BSP_Pwm_StopChannel((Bsp_Pwm_Channel_e)i) != ERR_OK) {
            result = ERR_HW_FAULT; /* 不提前返回，继续处理其余通道 */
        }
    }
    return result;
}

ErrorCode_e BSP_Pwm_SetPulse(Bsp_Pwm_Channel_e channel, uint32_t pulse)
{
    if (!channel_valid(channel)) {
        return ERR_INVALID_PARAM;
    }
    if (pulse > HW_PWM_TIM_PERIOD) {
        return ERR_INVALID_PARAM;
    }
    if (!timer_ready()) { return ERR_INVALID_STATE; }
    __HAL_TIM_SET_COMPARE(&htim3, s_tim_channel[channel], pulse);
    return ERR_OK;
}
