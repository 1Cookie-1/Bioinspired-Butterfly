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

ErrorCode_e BSP_Pwm_Init(void)
{
    /* CubeMX 已配置 TIM3；此处确保通道处于停止状态（安全） */
    return BSP_Pwm_Stop();
}

ErrorCode_e BSP_Pwm_Start(void)
{
    if (!timer_ready()) { return ERR_INVALID_STATE; }
    for (uint32_t i = 0; i < BSP_PWM_CH_COUNT; ++i) {
        if (HAL_TIM_PWM_Start(&htim3, s_tim_channel[i]) != HAL_OK) {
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
        /* 先关闭通道，再清零比较值；两者均幂等，可重复安全调用 */
        if (HAL_TIM_PWM_Stop(&htim3, s_tim_channel[i]) != HAL_OK) {
            result = ERR_HW_FAULT; /* 不提前返回，继续处理其余通道 */
        }
        __HAL_TIM_SET_COMPARE(&htim3, s_tim_channel[i], 0U);
    }
    return result;
}

ErrorCode_e BSP_Pwm_SetPulse(Bsp_Pwm_Channel_e channel, uint32_t pulse)
{
    if ((unsigned)channel >= BSP_PWM_CH_COUNT) {
        return ERR_INVALID_PARAM;
    }
    if (pulse > HW_PWM_TIM_PERIOD) {
        return ERR_INVALID_PARAM;
    }
    if (!timer_ready()) { return ERR_INVALID_STATE; }
    __HAL_TIM_SET_COMPARE(&htim3, s_tim_channel[channel], pulse);
    return ERR_OK;
}
