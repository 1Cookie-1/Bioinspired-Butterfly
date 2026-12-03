#ifndef BUTTERFLY_BSP_BOARD_H
#define BUTTERFLY_BSP_BOARD_H

#include "error_code.h"

/** 执行 HAL、已有时钟和 MX 外设初始化，保持 PWM 关闭。
 * 返回可返回的 HAL 初始化错误；CubeMX 时钟/MX 初始化失败仍进入
 * 原有 Error_Handler 死循环。此接口仅由固件入口调用一次。
 */
ErrorCode_t Bsp_Board_Init(void);

/** 等待下一次中断，SysTick 唤醒后继续 Super Loop；无 RTOS。 */
void Bsp_Board_Idle(void);

#endif
