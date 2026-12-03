#ifndef BUTTERFLY_COMMON_TIME_H
#define BUTTERFLY_COMMON_TIME_H

#include "common_types.h"

/** 返回 now - since 的无符号毫秒差，允许一次 uint32_t 回绕。
 * 两次观测实际间隔必须小于 2^32 ms；本接口不读取硬件时钟。
 */
TimeMs_t Common_Time_ElapsedMs(TimeMs_t now, TimeMs_t since);

#endif
