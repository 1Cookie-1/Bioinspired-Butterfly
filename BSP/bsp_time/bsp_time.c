#include "bsp_time.h"

#include "stm32f1xx_hal.h"

TimeMs_t Bsp_Time_NowMs(void)
{
    return HAL_GetTick();
}
