/**
 * @file    bsp_time.h
 * @brief   时间板级接口：毫秒时间基准。
 *          上层模块通过本接口获取时间，禁止直接调用 HAL_GetTick/HAL_Delay。
 */
#ifndef BSP_TIME_H
#define BSP_TIME_H

#include "common_types.h"
#include "error_code.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  初始化时间基准。
 *         SysTick 已由 HAL_Init 启动，当前返回 ERR_OK，不检测实际时钟。
 */
ErrorCode_e BSP_Time_Init(void);

/**
 * @brief  获取自启动以来的毫秒时间戳。
 * @return 毫秒计数值（uint32 回绕周期约 49.7 天）。
 */
TimeMs_t BSP_Time_GetMs(void);

/**
 * @brief  阻塞延时。
 * @param  ms 延时毫秒数。
 */
void BSP_Time_DelayMs(TimeMs_t ms);

#ifdef __cplusplus
}
#endif

#endif /* BSP_TIME_H */
