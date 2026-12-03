#ifndef BUTTERFLY_APP_STATE_H
#define BUTTERFLY_APP_STATE_H

#include "common_types.h"
#include "error_code.h"

typedef enum {
    APP_STATE_INIT = 0,
    APP_STATE_IDLE,
    APP_STATE_READY,
    APP_STATE_RUNNING,
    APP_STATE_ERROR
} App_State_t;

typedef enum {
    APP_EVENT_INITIALIZED = 0,
    APP_EVENT_PREPARE,
    APP_EVENT_START,
    APP_EVENT_STOP,
    APP_EVENT_TICK,
    APP_EVENT_FAULT
} App_StateEvent_t;

typedef struct {
    App_State_t state;
} App_StateMachine_t;

/** 初始化调用者持有的状态机；NULL 无操作。不操作任何硬件。 */
void App_State_Init(App_StateMachine_t *machine);

/** 按事件推进状态机，返回统一错误码。
 * execution_permitted 必须由未来的硬件就绪与启动授权共同决定。
 * 只有显式 START 事件可进入 RUNNING；许可丢失退回 IDLE。
 * FAULT 和非法状态锁存 ERROR，ERROR 只能在系统复位后重新初始化。
 */
ErrorCode_t App_State_Update(App_StateMachine_t *machine,
                            App_StateEvent_t event,
                            bool execution_permitted);

#endif
