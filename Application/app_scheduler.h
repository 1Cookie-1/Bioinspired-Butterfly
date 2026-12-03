/**
 * @file    app_scheduler.h
 * @brief   裸机 Super Loop 调度器接口。
 *          按固定周期调度状态机、按键扫描与 LED 刷新。
 */
#ifndef APP_SCHEDULER_H
#define APP_SCHEDULER_H

#include "error_code.h"

#ifdef __cplusplus
extern "C" {
#endif

/** @brief 初始化调度器；清空按键防抖状态并记录起始时间。 */
ErrorCode_e App_Scheduler_Init(void);

/**
 * @brief  执行一次调度（在主循环中反复调用）。
 * @return ERR_OK；未初始化返回 ERR_INVALID_STATE；状态/按键错误向上传递。
 */
ErrorCode_e App_Scheduler_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_SCHEDULER_H */
