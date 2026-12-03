/**
 * @file    app.h
 * @brief   整机应用层入口接口。
 *          App_Init / App_Loop 供 app_entry.c 调用；仅主循环上下文使用。
 */
#ifndef APP_H
#define APP_H

#include "error_code.h"
#include "app_state.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  应用初始化：初始化 BSP、状态机与调度器。
 *         包含板级初始化；成功同步进入 IDLE，失败锁存首因并尽力停止输出。
 *         重复成功调用不重置状态；失败后只能 MCU 复位恢复。
 */
ErrorCode_e App_Init(void);

/**
 * @brief  应用主循环；未完成初始化/已故障时禁止正常调度。
 */
ErrorCode_e App_Loop(void);

/**
 * @brief  故障处理：停止执行器并进入 ERROR 状态。
 */
void App_Fault_Handler(App_FaultSource_e source, ErrorCode_e reason);

/** 首个停机错误（独立于根因）；ERR_OK 表示停机调用未报错，非物理停机证明。 */
ErrorCode_e App_GetStopError(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
