/** Application assembly and fault boundary; main-loop context only. */
#include "app.h"
#include "app_scheduler.h"
#include "bsp_board.h"
#include "bsp_gpio.h"
#include "bsp_time.h"
#include "bsp_pwm.h"
#include "bsp_uart.h"
#include "app_link.h"
#include "attitude_service.h"
#include "jy61_diag.h"
#include "servo.h"
#include "servo_control.h"
#include "wing_control.h"
#include "actuator.h"
#include <stdbool.h>

static bool s_init_started;
static bool s_ready;
static ErrorCode_e s_stop_error;

void App_Fault_Handler(App_FaultSource_e source, ErrorCode_e reason)
{
    ErrorCode_e result;
    s_ready = false;
    App_State_LatchFault(source, reason); /* Preserve cause before stopping outputs. */
    WingControl_Stop();                  /* First cancel any periodic target writer. */
    result = Actuator_LatchFault(App_State_GetFault().code);
    if (s_stop_error == ERR_OK) { s_stop_error = result; }
    /* Stop and synchronize both managed servo channels through Servo. */
    result = ServoControl_HandleFault(App_State_GetFault().code);
    if (s_stop_error == ERR_OK) { s_stop_error = result; }
    /* BSP checks readiness; attempt PWM stop even when driver stop fails. */
    result = BSP_Pwm_Stop();
    if (s_stop_error == ERR_OK) { s_stop_error = result; }
    result = BSP_Uart_Abort();
    if (s_stop_error == ERR_OK) { s_stop_error = result; }
    App_Link_OnTransportAbort();
}

ErrorCode_e App_GetStopError(void) { return s_stop_error; }

static ErrorCode_e init_failed(App_FaultSource_e source, ErrorCode_e reason)
{
    App_Fault_Handler(source, reason);
    return App_State_GetFault().code;
}

/*
 * fatal路径已由执行层停两路并锁存。这里有界地给关键FAILED/CANCELED终态
 * 泵送机会；返回ERR_OK表示尚未完成、下一轮继续，不是清除故障。
 */
static ErrorCode_e servo_fault_drain(ErrorCode_e reason)
{
    App_Link_NotifyServoFault(reason);
    if (App_Link_Service() == ERR_OK && App_Link_HasCriticalWork()) {
        return ERR_OK;
    }
    return init_failed(APP_FAULT_SERVO_EXEC, reason);
}

ErrorCode_e App_Init(void)
{
    ErrorCode_e result;
    if (App_State_Get() == APP_STATE_ERROR) {
        return init_failed(App_State_GetFault().source, App_State_GetFault().code);
    }
    if (s_init_started) { return s_ready ? ERR_OK : ERR_INVALID_STATE; }
    s_init_started = true;
    App_State_Init();

    result = Bsp_Board_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_BOARD_INIT, result); }
    /* Board stopped PWM. Verify outputs before software dependencies. */
    result = BSP_Pwm_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_PWM_INIT, result); }
    /* Execution manager initializes both servo channels and never starts them. */
    result = ServoControl_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_SERVO_INIT, result); }
    WingControl_Init();
    result = BSP_Uart_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_UART_INIT, result); }
    result = BSP_DebugUart_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_DEBUG_INIT, result); }
    App_Link_Init();
    /* Sensor is auxiliary: init failure stays local and is retryable, never aborts UART1/2. */
    (void)AttitudeService_Init();
#if JY61_DIAG_ENABLE
    Jy61Diag_Init();
#endif
    result = BSP_Time_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_TIME_INIT, result); }
    result = BSP_Gpio_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_GPIO_INIT, result); }
    result = App_Scheduler_Init();
    if (result != ERR_OK) { return init_failed(APP_FAULT_SCHEDULER_INIT, result); }
    result = App_State_PostEvent(APP_EVENT_INIT_DONE);
    if (result == ERR_OK) { result = App_State_Update(); }
    if (result != ERR_OK) { return init_failed(APP_FAULT_STATE, result); }
    s_ready = true;
    return ERR_OK;
}

ErrorCode_e App_Loop(void)
{
    ErrorCode_e result;
    if (App_State_Get() == APP_STATE_ERROR) {
        return init_failed(App_State_GetFault().source, App_State_GetFault().code);
    }
    if (!s_ready) { return ERR_INVALID_STATE; }
    if (Actuator_GetFault() != ERR_OK) {
        return init_failed(APP_FAULT_ACTUATOR, Actuator_GetFault());
    }
    /* 非阻塞推进等待自然更新的启动事务；不在主循环忙等。 */
    (void)ServoControl_Poll();
    if (ServoControl_GetFault() != ERR_OK) {
        return servo_fault_drain(ServoControl_GetFault());
    }
    if (WingControl_GetFault() != ERR_OK) {
        return servo_fault_drain(WingControl_GetFault());
    }
    result = WingControl_Poll(BSP_Time_GetMs());
    if (result != ERR_OK) {
        if (ServoControl_GetFault() != ERR_OK) {
            return servo_fault_drain(ServoControl_GetFault());
        }
        App_Fault_Handler(APP_FAULT_SERVO_EXEC, result);
        return result;
    }
    result = App_Scheduler_Run();
    if (result != ERR_OK) {
        App_Fault_Handler(APP_FAULT_SCHEDULER, result);
        return result;
    }
    result = App_Link_Poll();
    if (result != ERR_OK) {
        if (ServoControl_GetFault() != ERR_OK) {
            return servo_fault_drain(ServoControl_GetFault());
        }
        return init_failed(APP_FAULT_UART, result);
    }
    if (ServoControl_GetFault() != ERR_OK) {
        return servo_fault_drain(ServoControl_GetFault());
    }
    if (WingControl_GetFault() != ERR_OK) {
        return servo_fault_drain(WingControl_GetFault());
    }
    /* Bounded USART3 consumption; sensor faults do not latch the actuator fault boundary. */
    (void)AttitudeService_Poll(BSP_Time_GetMs());
#if JY61_DIAG_ENABLE
    Jy61Diag_Poll(BSP_Time_GetMs());
#endif
    if (App_State_Get() == APP_STATE_ERROR) {
        return init_failed(App_State_GetFault().source, App_State_GetFault().code);
    }
    return result;
}
