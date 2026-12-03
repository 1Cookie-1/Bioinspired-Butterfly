/**
 * @file    bsp_time.c
 * @brief   时间板级接口实现：封装 HAL 时间函数。
 */
#include "bsp_time.h"
#include "stm32f1xx_hal.h"

ErrorCode_e BSP_Time_Init(void)
{
    /* SysTick 已由 HAL_Init 启动，无需额外初始化 */
    return ERR_OK;
}

TimeMs_t BSP_Time_GetMs(void)
{
    return (TimeMs_t)HAL_GetTick();
}

void BSP_Time_DelayMs(TimeMs_t ms)
{
    HAL_Delay(ms);
}
