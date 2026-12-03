#include "app_state.h"

void App_State_Init(App_StateMachine_t *machine)
{
    if (machine != NULL) {
        machine->state = APP_STATE_INIT;
    }
}

ErrorCode_t App_State_Update(App_StateMachine_t *machine,
                            App_StateEvent_t event,
                            bool execution_permitted)
{
    if (machine == NULL) {
        return ERROR_INVALID_ARGUMENT;
    }
    if (machine->state < APP_STATE_INIT || machine->state > APP_STATE_ERROR) {
        machine->state = APP_STATE_ERROR;
        return ERROR_INVALID_STATE;
    }
    if (event == APP_EVENT_FAULT) {
        machine->state = APP_STATE_ERROR;
        return ERROR_NONE;
    }
    if (machine->state == APP_STATE_ERROR) {
        return ERROR_INVALID_STATE;
    }
    /* 先撤销运行许可，避免异常事件绕过安全退回。 */
    if (!execution_permitted &&
        (machine->state == APP_STATE_READY || machine->state == APP_STATE_RUNNING)) {
        machine->state = APP_STATE_IDLE;
        return event == APP_EVENT_STOP ? ERROR_NONE : ERROR_NOT_READY;
    }
    if (event < APP_EVENT_INITIALIZED || event > APP_EVENT_FAULT) {
        return ERROR_INVALID_ARGUMENT;
    }

    switch (event) {
    case APP_EVENT_INITIALIZED:
        if (machine->state == APP_STATE_INIT) {
            machine->state = APP_STATE_IDLE;
            return ERROR_NONE;
        }
        break;
    case APP_EVENT_PREPARE:
        if (machine->state == APP_STATE_IDLE) {
            if (!execution_permitted) {
                return ERROR_NOT_READY;
            }
            machine->state = APP_STATE_READY;
            return ERROR_NONE;
        }
        break;
    case APP_EVENT_START:
        if (machine->state == APP_STATE_READY) {
            machine->state = APP_STATE_RUNNING;
            return ERROR_NONE;
        }
        break;
    case APP_EVENT_STOP:
        if (machine->state != APP_STATE_INIT) {
            machine->state = APP_STATE_IDLE;
            return ERROR_NONE;
        }
        break;
    case APP_EVENT_TICK:
        return ERROR_NONE;
    case APP_EVENT_FAULT:
    default:
        break;
    }
    return ERROR_INVALID_STATE;
}
