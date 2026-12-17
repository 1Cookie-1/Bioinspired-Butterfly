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

/* 不访问尚未由 CubeMX 初始化/开启时钟的寄存器。 */
static bool timer_ready(void)
{
    return htim3.Instance == TIM3 && __HAL_RCC_TIM3_IS_CLK_ENABLED();
}

static bool channel_valid(Bsp_Pwm_Channel_e channel)
{
    return (unsigned)channel < BSP_PWM_CH_COUNT;
}

ErrorCode_e BSP_Pwm_Init(void)
{
    /* CubeMX 已配置 TIM3；此处确保通道处于停止状态（安全） */
    return BSP_Pwm_Stop();
}

ErrorCode_e BSP_Pwm_StartChannel(Bsp_Pwm_Channel_e channel)
{
    uint32_t hal_channel;

    if (!channel_valid(channel)) { return ERR_INVALID_PARAM; }
    if (!timer_ready()) { return ERR_INVALID_STATE; }

    hal_channel = s_tim_channel[channel];
    if (HAL_TIM_PWM_Start(&htim3, hal_channel) != HAL_OK) {
        /* 启动失败时只回退本通道，不影响其他通道。 */
        (void)HAL_TIM_PWM_Stop(&htim3, hal_channel);
        __HAL_TIM_SET_COMPARE(&htim3, hal_channel, 0U);
        return ERR_HW_FAULT;
    }
    return ERR_OK;
}

ErrorCode_e BSP_Pwm_StopChannel(Bsp_Pwm_Channel_e channel)
{
    uint32_t hal_channel;
    ErrorCode_e result = ERR_OK;

    if (!channel_valid(channel)) { return ERR_INVALID_PARAM; }
    if (!timer_ready()) { return ERR_INVALID_STATE; }

    hal_channel = s_tim_channel[channel];
    if (HAL_TIM_PWM_Stop(&htim3, hal_channel) != HAL_OK) {
        result = ERR_HW_FAULT;
    }
    /* 即使 HAL 停止失败，也清零比较值并继续向调用方报告失败。 */
    __HAL_TIM_SET_COMPARE(&htim3, hal_channel, 0U);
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
