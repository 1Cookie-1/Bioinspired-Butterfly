/**
 * @file    common_time.c
 * @brief   纯逻辑时间差实现：无符号减法天然处理 32 位回绕。
 */
#include "common_time.h"

TimeMs_t Common_Time_ElapsedMs(TimeMs_t now, TimeMs_t since)
{
    return (TimeMs_t)(now - since);
}
