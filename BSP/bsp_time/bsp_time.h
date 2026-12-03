#ifndef BUTTERFLY_BSP_TIME_H
#define BUTTERFLY_BSP_TIME_H

#include "common_types.h"

/** 获取启动后的毫秒计数，约 49.7 天回绕。仅在 BSP 初始化后使用。 */
TimeMs_t Bsp_Time_NowMs(void);

#endif
