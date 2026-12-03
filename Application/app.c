#include "app.h"

#include "app_scheduler.h"
#include "bsp_pwm.h"
#include "bsp_time.h"

static App_StateMachine_t s_machine = {APP_STATE_INIT};
static App_Scheduler_t s_scheduler;
static ErrorCode_t s_fault = ERROR_NONE;
static bool s_initialized;

/* 第一阶段没有具体执行器、硬件就绪判定和授权来源，始终禁止运行。
 * 后续必须一起接入真实驱动、就绪检查和明确许可，不能仅修改配置开关。
 */
static bool App_ExecutionPermitted(void)
{
    return false;
}

void App_Fault_Handler(ErrorCode_t error)
{
    if (s_fault == ERROR_NONE) {
        s_fault = error == ERROR_NONE ? ERROR_INVALID_ARGUMENT : error;
    }
    (void)App_State_Update(&s_machine, APP_EVENT_FAULT, false);
    /* 关闭失败不会清除首个故障；后续 ERROR 节拍会再次尝试关闭。 */
    (void)Bsp_Pwm_DisableAll();
}

ErrorCode_t App_Init(void)
{
    if (s_fault != ERROR_NONE) {
        return s_fault;
    }
    if (s_initialized) {
        return ERROR_INVALID_STATE;
    }
    ErrorCode_t result = Bsp_Pwm_DisableAll();
    if (result != ERROR_NONE) {
        App_Fault_Handler(result);
        return result;
    }
    App_State_Init(&s_machine);
    App_Scheduler_Init(&s_scheduler, Bsp_Time_NowMs());
    s_initialized = true;
    return App_State_Update(&s_machine, APP_EVENT_INITIALIZED, false);
}

static ErrorCode_t App_Request(App_StateEvent_t event)
{
    if (!s_initialized || s_machine.state == APP_STATE_ERROR) {
        return ERROR_INVALID_STATE;
    }
    return App_State_Update(&s_machine, event, App_ExecutionPermitted());
}

ErrorCode_t App_Request_Prepare(void)
{
    return App_Request(APP_EVENT_PREPARE);
}

ErrorCode_t App_Request_Start(void)
{
    return App_Request(APP_EVENT_START);
}

ErrorCode_t App_Request_Stop(void)
{
    ErrorCode_t result = Bsp_Pwm_DisableAll();
    if (result != ERROR_NONE) {
        App_Fault_Handler(result);
        return result;
    }
    return App_Request(APP_EVENT_STOP);
}

void App_Loop(void)
{
    if (!s_initialized) {
        if (s_fault != ERROR_NONE) {
            (void)Bsp_Pwm_DisableAll();
        }
        return;
    }
    if (!App_Scheduler_Poll(&s_scheduler, Bsp_Time_NowMs())) {
        return;
    }
    if (s_machine.state != APP_STATE_ERROR) {
        ErrorCode_t result = App_State_Update(&s_machine, APP_EVENT_TICK,
                                               App_ExecutionPermitted());
        if (result != ERROR_NONE && result != ERROR_NOT_READY) {
            App_Fault_Handler(result);
        }
    }
    if (s_machine.state != APP_STATE_RUNNING) {
        ErrorCode_t result = Bsp_Pwm_DisableAll();
        if (result != ERROR_NONE) {
            App_Fault_Handler(result);
        }
    }
}

App_State_t App_Get_State(void)
{
    return s_machine.state;
}

ErrorCode_t App_Get_Fault(void)
{
    return s_fault;
}
