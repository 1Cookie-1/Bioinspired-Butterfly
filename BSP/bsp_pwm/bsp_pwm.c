#include "bsp_pwm.h"

#include <stddef.h>

#include "tim.h"

ErrorCode_t Bsp_Pwm_DisableAll(void)
{
    static const uint32_t channels[] = {
        TIM_CHANNEL_1, TIM_CHANNEL_2, TIM_CHANNEL_3, TIM_CHANNEL_4
    };
    ErrorCode_t result = ERROR_NONE;

    if (__HAL_RCC_TIM3_IS_CLK_ENABLED() == 0U) {
        return ERROR_NONE;
    }
    if (htim3.Instance != TIM3) {
        return ERROR_NOT_READY;
    }

    /* 即使某次关闭失败，仍尝试关闭其他通道。 */
    for (size_t i = 0U; i < sizeof(channels) / sizeof(channels[0]); ++i) {
        if (HAL_TIM_PWM_Stop(&htim3, channels[i]) != HAL_OK) {
            result = ERROR_HARDWARE;
        }
        __HAL_TIM_SET_COMPARE(&htim3, channels[i], 0U);
    }
    /* 立即更新预装载寄存器；不启动计数器或任何输出通道。 */
    if (HAL_TIM_GenerateEvent(&htim3, TIM_EVENTSOURCE_UPDATE) != HAL_OK) {
        result = ERROR_HARDWARE;
    }
    return result;
}
