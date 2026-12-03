#ifndef BUTTERFLY_APP_SCHEDULER_H
#define BUTTERFLY_APP_SCHEDULER_H

#include "common_types.h"

typedef struct {
    TimeMs_t last_update_ms;
} App_Scheduler_t;

/** 初始化单个状态检查节拍；now 为毫秒时间，NULL 无操作。 */
void App_Scheduler_Init(App_Scheduler_t *scheduler, TimeMs_t now);

/** 到期返回 true 并更新时间；NULL 返回 false。
 * 允许计数回绕，调用间隔须小于 2^32 ms。
 * 延迟时只执行一次，不积压补跑任务；不阻塞、不分配内存。
 */
bool App_Scheduler_Poll(App_Scheduler_t *scheduler, TimeMs_t now);

#endif
