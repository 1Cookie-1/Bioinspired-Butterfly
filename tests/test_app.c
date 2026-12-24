#include "test_framework.h"
#include "app.h"
#include "app_scheduler.h"
#include "bsp_board.h"
#include "bsp_gpio.h"
#include "bsp_pwm.h"
#include "bsp_uart.h"
#include "bsp_time.h"
#include "actuator.h"
#include <string.h>

static const char *stage;
static int board_calls, pwm_calls, servo_calls, uart_calls, debug_calls, time_calls, gpio_calls, sched_init_calls, sched_run_calls, stop_calls, actuator_latch_calls, uart_abort_calls, link_calls;
static ErrorCode_e stop_result;
static TimeMs_t fake_now;
static ErrorCode_e run_result;
static ErrorCode_e actuator_stop_result;
static ErrorCode_e link_result;
static int wing_inits, wing_stops, wing_polls;
static char order[16];
static unsigned order_count;

static void track(char which) { order[order_count++]=which; }

ErrorCode_e Bsp_Board_Init(void) { track('B'); ++board_calls; return strcmp(stage,"board")==0 ? ERR_HW_FAULT : ERR_OK; }
void Bsp_Board_Idle(void) {}
ErrorCode_e BSP_Pwm_Init(void) { track('P'); ++pwm_calls; return strcmp(stage,"pwm")==0 ? ERR_HW_FAULT : ERR_OK; }
ErrorCode_e ServoControl_Init(void) { track('V'); ++servo_calls; return strcmp(stage,"servo")==0 ? ERR_HW_FAULT : ERR_OK; }
ErrorCode_e ServoControl_Poll(void) { return ERR_OK; }
ErrorCode_e ServoControl_GetFault(void) { return ERR_OK; }
ErrorCode_e ServoControl_HandleFault(ErrorCode_e reason) { (void)reason; return ERR_OK; }
void WingControl_Init(void) { ++wing_inits; }
void WingControl_Stop(void) { ++wing_stops; }
ErrorCode_e WingControl_Poll(TimeMs_t now_ms) { (void)now_ms; ++wing_polls; return ERR_OK; }
ErrorCode_e WingControl_GetFault(void) { return ERR_OK; }
ErrorCode_e BSP_Uart_Init(void) { track('U'); ++uart_calls; return strcmp(stage,"uart_init")==0 ? ERR_HW_FAULT : ERR_OK; }
ErrorCode_e BSP_DebugUart_Init(void) { track('D'); ++debug_calls; return strcmp(stage,"debug_init")==0 ? ERR_HW_FAULT : ERR_OK; }
ErrorCode_e BSP_Pwm_Stop(void) { ++stop_calls; return stop_result; }
ErrorCode_e BSP_Uart_Abort(void) { ++uart_abort_calls; return actuator_stop_result == ERR_BUSY ? ERR_HW_FAULT : ERR_OK; }
ErrorCode_e BSP_Time_Init(void) { track('T'); ++time_calls; return strcmp(stage,"time")==0 ? ERR_TIMEOUT : ERR_OK; }
TimeMs_t BSP_Time_GetMs(void) { return fake_now; }
ErrorCode_e BSP_Gpio_Init(void) { track('G'); ++gpio_calls; return strcmp(stage,"gpio")==0 ? ERR_HW_FAULT : ERR_OK; }
void BSP_Led_Off(void) {}
void BSP_Led_On(void) {}
void BSP_Led_Toggle(void) {}
ErrorCode_e App_Scheduler_Init(void)
{
    track('S'); ++sched_init_calls;
    if (strcmp(stage,"state_queue")==0) {
        for (int i=0;i<8;++i) { (void)App_State_PostEvent(APP_EVENT_INIT_DONE); }
    } else if (strcmp(stage,"state_transition")==0) {
        (void)App_State_PostEvent(APP_EVENT_START_REQUEST);
    }
    return strcmp(stage,"scheduler")==0 ? ERR_BUSY : ERR_OK;
}
ErrorCode_e App_Scheduler_Run(void) { ++sched_run_calls; return run_result; }
void App_Link_Init(void) {}
ErrorCode_e AttitudeService_Init(void) { return ERR_OK; }
ErrorCode_e AttitudeService_Poll(TimeMs_t now_ms) { (void)now_ms; return ERR_OK; }
ErrorCode_e App_Link_Poll(void) { ++link_calls; return link_result; }
ErrorCode_e App_Link_Service(void) { return ERR_OK; }
void App_Link_NotifyServoFault(ErrorCode_e reason) { (void)reason; }
bool App_Link_HasCriticalWork(void) { return false; }
void App_Link_OnTransportAbort(void) {}
ErrorCode_e Actuator_LatchFault(ErrorCode_e code) { (void)code; ++actuator_latch_calls; return actuator_stop_result; }
ErrorCode_e Actuator_GetFault(void) { return ERR_OK; }

static int run_case(const char *which)
{
    ErrorCode_e result;
    stage = which;
    stop_result = ERR_OK;
    link_result = ERR_OK;
    TEST_ASSERT_EQ_INT(App_Loop(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(sched_run_calls, 0);
    if (strcmp(which,"early_fault")==0) {
        App_Fault_Handler(APP_FAULT_EXTERNAL,ERR_OK);
        App_Fault_Handler(APP_FAULT_TIME_INIT,ERR_TIMEOUT);
        TEST_ASSERT_EQ_INT(App_Init(),ERR_UNKNOWN);
        TEST_ASSERT_EQ_INT(App_State_Get(),APP_STATE_ERROR);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source,APP_FAULT_EXTERNAL);
        TEST_ASSERT_EQ_INT(App_State_GetFault().code,ERR_UNKNOWN);
        TEST_ASSERT_EQ_INT(board_calls,0);
        TEST_ASSERT_EQ_INT(sched_init_calls,0);
        TEST_ASSERT_EQ_INT(App_Loop(),ERR_UNKNOWN);
        TEST_ASSERT_EQ_INT(sched_run_calls,0);
        return 0;
    }
    result = App_Init();
    if (strcmp(which,"success")==0) {
        TEST_ASSERT_EQ_INT(result, ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_IDLE);
        TEST_ASSERT_EQ_INT(board_calls, 1);
        TEST_ASSERT_EQ_INT(pwm_calls, 1);
        TEST_ASSERT_EQ_INT(servo_calls, 1);
        TEST_ASSERT_EQ_INT(wing_inits, 1);
        TEST_ASSERT_EQ_INT(uart_calls, 1);
        TEST_ASSERT_EQ_INT(debug_calls, 1);
        TEST_ASSERT_EQ_INT(time_calls, 1);
        TEST_ASSERT_EQ_INT(gpio_calls, 1);
        TEST_ASSERT_EQ_INT(sched_init_calls, 1);
        TEST_ASSERT_EQ_STR(order, "BPVUDTGS");
        TEST_ASSERT_EQ_INT(App_Init(), ERR_OK);
        TEST_ASSERT_EQ_INT(board_calls, 1);
        TEST_ASSERT_EQ_INT(servo_calls, 1);
        TEST_ASSERT_EQ_INT(uart_calls, 1);
        TEST_ASSERT_EQ_INT(debug_calls, 1);
        TEST_ASSERT_EQ_INT(App_Loop(), ERR_OK);
        TEST_ASSERT_EQ_INT(wing_polls, 1);
        TEST_ASSERT_EQ_INT(sched_run_calls, 1);
        TEST_ASSERT_EQ_INT(link_calls, 1);
        run_result=ERR_BUSY;
        TEST_ASSERT_EQ_INT(App_Loop(), ERR_BUSY);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source, APP_FAULT_SCHEDULER);
        TEST_ASSERT_EQ_INT(App_State_GetFault().code, ERR_BUSY);
        TEST_ASSERT_EQ_INT(stop_calls, 1);
        TEST_ASSERT_EQ_INT(actuator_latch_calls, 1);
        TEST_ASSERT_EQ_INT(uart_abort_calls, 1);
        TEST_ASSERT(wing_stops >= 1);
        TEST_ASSERT_EQ_INT(App_Loop(), ERR_BUSY);
        TEST_ASSERT_EQ_INT(sched_run_calls, 2);
        TEST_ASSERT_EQ_INT(link_calls, 1);
        return 0;
    }
    if (strcmp(which,"uart_runtime")==0) {
        TEST_ASSERT_EQ_INT(result, ERR_OK);
        TEST_ASSERT_EQ_INT(uart_calls, 1);
        link_result = ERR_HW_FAULT;
        TEST_ASSERT_EQ_INT(App_Loop(), ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source, APP_FAULT_UART);
        TEST_ASSERT_EQ_INT(App_State_GetFault().code, ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(sched_run_calls, 1);
        TEST_ASSERT_EQ_INT(link_calls, 1);
        TEST_ASSERT_EQ_INT(stop_calls, 1);
        TEST_ASSERT_EQ_INT(uart_abort_calls, 1);
        TEST_ASSERT_EQ_INT(App_Loop(), ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(sched_run_calls, 1);
        TEST_ASSERT_EQ_INT(link_calls, 1); /* fault latched: no further consumption */
        return 0;
    }
    if (strcmp(which,"fault")==0) {
        stop_result=ERR_HW_FAULT;
        App_Fault_Handler(APP_FAULT_EXTERNAL, ERR_TIMEOUT);
        actuator_stop_result=ERR_BUSY;
        App_Fault_Handler(APP_FAULT_EXTERNAL, ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source, APP_FAULT_EXTERNAL);
        TEST_ASSERT_EQ_INT(App_State_GetFault().code, ERR_TIMEOUT);
        TEST_ASSERT_EQ_INT(stop_calls, 2);
        TEST_ASSERT_EQ_INT(wing_stops, 2);
        TEST_ASSERT_EQ_INT(uart_abort_calls, 2);
        TEST_ASSERT_EQ_INT(App_GetStopError(), ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(App_Init(), ERR_TIMEOUT);
        TEST_ASSERT_EQ_INT(board_calls, 1);
        TEST_ASSERT_EQ_INT(App_Loop(), ERR_TIMEOUT);
        TEST_ASSERT_EQ_INT(sched_run_calls, 0);
        return 0;
    }
    ErrorCode_e expected = strcmp(which,"time")==0 ? ERR_TIMEOUT :
                           strcmp(which,"state_transition")==0 ? ERR_INVALID_STATE :
                           (strcmp(which,"scheduler")==0 || strcmp(which,"state_queue")==0) ? ERR_BUSY : ERR_HW_FAULT;
    App_FaultSource_e source = strcmp(which,"board")==0 ? APP_FAULT_BOARD_INIT :
                               strcmp(which,"pwm")==0 ? APP_FAULT_PWM_INIT :
                               strcmp(which,"servo")==0 ? APP_FAULT_SERVO_INIT :
                               strcmp(which,"uart_init")==0 ? APP_FAULT_UART_INIT :
                               strcmp(which,"debug_init")==0 ? APP_FAULT_DEBUG_INIT :
                               strcmp(which,"time")==0 ? APP_FAULT_TIME_INIT :
                               strcmp(which,"gpio")==0 ? APP_FAULT_GPIO_INIT :
                               strcmp(which,"scheduler")==0 ? APP_FAULT_SCHEDULER_INIT : APP_FAULT_STATE;
    TEST_ASSERT_EQ_INT(result, expected);
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
    TEST_ASSERT_EQ_INT(App_State_GetFault().source, source);
    TEST_ASSERT_EQ_INT(App_State_GetFault().code, expected);
    TEST_ASSERT_EQ_INT(stop_calls, 1);
    TEST_ASSERT_EQ_INT(App_Loop(), expected);
    TEST_ASSERT_EQ_INT(sched_run_calls, 0);
    TEST_ASSERT_EQ_INT(App_Init(), expected);
    TEST_ASSERT_EQ_INT(board_calls, 1);
    if (strcmp(which,"board")==0) {
        TEST_ASSERT_EQ_INT(pwm_calls, 0);
        TEST_ASSERT_EQ_INT(servo_calls, 0);
        TEST_ASSERT_EQ_INT(uart_calls, 0);
        TEST_ASSERT_EQ_INT(debug_calls, 0);
        TEST_ASSERT_EQ_INT(time_calls, 0);
    } else if (strcmp(which,"pwm")==0) {
        TEST_ASSERT_EQ_INT(servo_calls, 0);
        TEST_ASSERT_EQ_INT(uart_calls, 0);
        TEST_ASSERT_EQ_INT(debug_calls, 0);
        TEST_ASSERT_EQ_INT(time_calls, 0);
    } else if (strcmp(which,"servo")==0) {
        TEST_ASSERT_EQ_INT(uart_calls, 0);
        TEST_ASSERT_EQ_INT(debug_calls, 0);
        TEST_ASSERT_EQ_INT(time_calls, 0);
        TEST_ASSERT_EQ_INT(gpio_calls, 0);
        TEST_ASSERT_EQ_INT(sched_init_calls, 0);
    } else if (strcmp(which,"uart_init")==0) {
        TEST_ASSERT_EQ_INT(uart_calls, 1);
        TEST_ASSERT_EQ_INT(debug_calls, 0);
        TEST_ASSERT_EQ_INT(time_calls, 0);
        TEST_ASSERT_EQ_INT(gpio_calls, 0);
        TEST_ASSERT_EQ_INT(sched_init_calls, 0);
    } else if (strcmp(which,"debug_init")==0) {
        TEST_ASSERT_EQ_INT(debug_calls, 1);
        TEST_ASSERT_EQ_INT(time_calls, 0);
        TEST_ASSERT_EQ_INT(gpio_calls, 0);
        TEST_ASSERT_EQ_INT(sched_init_calls, 0);
    } else if (strcmp(which,"time")==0) {
        TEST_ASSERT_EQ_INT(gpio_calls, 0);
    } else if (strcmp(which,"gpio")==0) {
        TEST_ASSERT_EQ_INT(sched_init_calls, 0);
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc != 2) { TEST_ASSERT(0); TEST_SUMMARY(); }
    (void)run_case(argv[1]);
    TEST_SUMMARY();
}
