/**
 * @file    common_time.h
 * @brief   纯逻辑时间差计算（不依赖 HAL/BSP，可用于 PC 端单元测试）。
 */
#ifndef COMMON_TIME_H
#define COMMON_TIME_H

#include "common_types.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  计算 now - since 的无符号毫秒差，自动处理 uint32 回绕。
 * @param  now   当前毫秒时间戳。
 * @param  since 起始毫秒时间戳。
 * @return 经过的毫秒数。前提：两次观测的实际间隔小于 2^32 ms（约 49.7 天）。
 */
TimeMs_t Common_Time_ElapsedMs(TimeMs_t now, TimeMs_t since);

#ifdef __cplusplus
}
#endif

#endif /* COMMON_TIME_H */
