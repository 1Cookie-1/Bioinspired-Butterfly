/**
 * @file    app.h
 * @brief   整机应用层入口接口。
 *          App_Init / App_Loop / App_Fault_Handler 供 main.c 调用。
 */
#ifndef APP_H
#define APP_H

#include "error_code.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  应用初始化：初始化 BSP、状态机与调度器。
 *         执行器保持安全关闭状态。
 */
void App_Init(void);

/**
 * @brief  应用主循环（Super Loop），由 main.c 的 while(1) 调用。
 */
void App_Loop(void);

/**
 * @brief  故障处理：停止执行器并进入 ERROR 状态。
 */
void App_Fault_Handler(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
