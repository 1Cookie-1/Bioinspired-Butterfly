/**
 * @file    bsp_pwm.c
 * @brief   PWM 板级接口实现：封装 TIM3 HAL PWM。
 */
#include "bsp_pwm.h"
#include "hardware_config.h"
#include "tim.h"   /* CubeMX 生成的 TIM3 句柄 htim3 */

/* 通道编号 -> HAL 通道宏 的映射 */
static const uint32_t s_tim_channel[BSP_PWM_CH_COUNT] = {
    TIM_CHANNEL_1, TIM_CHANNEL_2, TIM_CHANNEL_3, TIM_CHANNEL_4
};

ErrorCode_e BSP_Pwm_Init(void)
{
    /* CubeMX 已配置 TIM3；此处确保通道处于停止状态（安全） */
    return BSP_Pwm_Stop();
}

ErrorCode_e BSP_Pwm_Start(void)
{
    for (uint32_t i = 0; i < BSP_PWM_CH_COUNT; ++i) {
        if (HAL_TIM_PWM_Start(&htim3, s_tim_channel[i]) != HAL_OK) {
            return ERR_HW_FAULT;
        }
    }
    return ERR_OK;
}

ErrorCode_e BSP_Pwm_Stop(void)
{
    for (uint32_t i = 0; i < BSP_PWM_CH_COUNT; ++i) {
        /* 先关闭通道，再清零比较值；两者均幂等，可重复安全调用 */
        if (HAL_TIM_PWM_Stop(&htim3, s_tim_channel[i]) != HAL_OK) {
            return ERR_HW_FAULT;
        }
        __HAL_TIM_SET_COMPARE(&htim3, s_tim_channel[i], 0U);
    }
    return ERR_OK;
}

ErrorCode_e BSP_Pwm_SetPulse(Bsp_Pwm_Channel_e channel, uint32_t pulse)
{
    if (channel >= BSP_PWM_CH_COUNT) {
        return ERR_INVALID_PARAM;
    }
    if (pulse > HW_PWM_TIM_PERIOD) {
        return ERR_INVALID_PARAM;
    }
    __HAL_TIM_SET_COMPARE(&htim3, s_tim_channel[channel], pulse);
    return ERR_OK;
}
