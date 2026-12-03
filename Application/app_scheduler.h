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

/** @brief 初始化调度器（记录各任务起始时间） */
void App_Scheduler_Init(void);

/**
 * @brief  执行一次调度（在主循环中反复调用）。
 * @return ERR_OK。
 */
ErrorCode_e App_Scheduler_Run(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_SCHEDULER_H */
