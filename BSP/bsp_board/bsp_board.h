/**
 * @file    bsp_board.h
 * @brief   板级初始化接口。
 *          由固件入口（Application/app_entry.c）调用，完成 HAL/时钟/
 *          CubeMX 外设初始化，并确保执行器（PWM）处于安全关闭状态。
 */
#ifndef BUTTERFLY_BSP_BOARD_H
#define BUTTERFLY_BSP_BOARD_H

#include "error_code.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  执行 HAL、系统时钟与 CubeMX 外设初始化，并停止全部 PWM 通道。
 * @return ERR_OK 成功；ERR_HW_FAULT 底层初始化/停止失败。
 * @note   仅由 App_Init 调用一次。生成的 void 时钟/MX 初始化失败会进入
 *         Core Error_Handler 死循环，不能经本接口返回（见 HARDWARE_TODO）。
 */
ErrorCode_e Bsp_Board_Init(void);

/**
 * @brief  Super Loop 空闲等待（WFI），由 SysTick 唤醒；无 RTOS。
 */
void Bsp_Board_Idle(void);

#ifdef __cplusplus
}
#endif

#endif /* BUTTERFLY_BSP_BOARD_H */
