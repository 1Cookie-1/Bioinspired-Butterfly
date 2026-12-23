/* Real application/state/scheduler/time/actuator, fake BSP only. */
#include "test_framework.h"
#include "app.h"
#include "actuator.h"
#include "bsp_board.h"
#include "bsp_time.h"
#include "bsp_gpio.h"
#include "bsp_pwm.h"
#include "bsp_uart.h"
#include "app_link.h"

static TimeMs_t now_ms;
static int board_calls, pwm_stops, actuator_stops, enables, servo_inits, uart_inits, debug_inits, uart_aborts;
static ErrorCode_e link_result;
ErrorCode_e Bsp_Board_Init(void) { ++board_calls; return ERR_OK; }
ErrorCode_e BSP_Time_Init(void) { return ERR_OK; }
TimeMs_t BSP_Time_GetMs(void) { return now_ms; }
ErrorCode_e BSP_Gpio_Init(void) { return ERR_OK; }
void BSP_Led_On(void) {}
void BSP_Led_Off(void) {}
ErrorCode_e BSP_Pwm_Init(void) { return ERR_OK; }
ErrorCode_e ServoControl_Init(void) { ++servo_inits; return ERR_OK; }
ErrorCode_e ServoControl_Poll(void) { return ERR_OK; }
ErrorCode_e ServoControl_GetFault(void) { return ERR_OK; }
ErrorCode_e ServoControl_HandleFault(ErrorCode_e reason) { (void)reason; return ERR_OK; }
ErrorCode_e BSP_Uart_Init(void) { ++uart_inits; return ERR_OK; }
ErrorCode_e BSP_DebugUart_Init(void) { ++debug_inits; return ERR_OK; }
ErrorCode_e BSP_Pwm_Stop(void) { ++pwm_stops; return ERR_OK; }
ErrorCode_e BSP_Uart_Abort(void) { ++uart_aborts; return ERR_OK; }
void App_Link_Init(void) {}
ErrorCode_e AttitudeService_Init(void) { return ERR_OK; }
ErrorCode_e AttitudeService_Poll(TimeMs_t now_ms) { (void)now_ms; return ERR_OK; }
ErrorCode_e App_Link_Poll(void) { return link_result; }
ErrorCode_e App_Link_Service(void) { return ERR_OK; }
void App_Link_NotifyServoFault(ErrorCode_e reason) { (void)reason; }
bool App_Link_HasCriticalWork(void) { return false; }
void App_Link_OnTransportAbort(void) {}
static ErrorCode_e driver_init(void *cfg) { (void)cfg; return ERR_OK; }
static ErrorCode_e driver_enable(void) { ++enables; return ERR_OK; }
static ErrorCode_e driver_stop(void) { ++actuator_stops; return ERR_OK; }

static void scans(unsigned count)
{
    for (unsigned i=0;i<count;++i) { now_ms+=10U; TEST_ASSERT_EQ_INT(App_Loop(),ERR_OK); }
}
int main(int argc,char **argv)
{
    TEST_ASSERT_EQ_INT(App_Init(),ERR_OK);
    TEST_ASSERT_EQ_INT(board_calls,1);
    TEST_ASSERT_EQ_INT(servo_inits,1);
    TEST_ASSERT_EQ_INT(uart_inits,1);
    TEST_ASSERT_EQ_INT(debug_inits,1);
    Actuator_Driver_t driver={driver_init,driver_enable,driver_stop,NULL};
    TEST_ASSERT_EQ_INT(Actuator_Register(ACTUATOR_TYPE_MOTOR,&driver),ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_Init(ACTUATOR_TYPE_MOTOR,NULL),ERR_OK);
    if (argc==2 && strcmp(argv[1],"normal")==0) {
        scans(3);
        TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST),ERR_OK);
        scans(1);
        TEST_ASSERT_EQ_INT(App_State_Get(),APP_STATE_READY);
        TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR),ERR_INVALID_STATE);
        TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST),ERR_OK);
        scans(1);
        TEST_ASSERT_EQ_INT(App_State_Get(),APP_STATE_RUNNING);
        TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR),ERR_INVALID_STATE);
        TEST_ASSERT_EQ_INT(enables,0);
        TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_STOP_REQUEST),ERR_OK);
        scans(1);
        TEST_ASSERT_EQ_INT(App_State_Get(),APP_STATE_IDLE);
        TEST_ASSERT_EQ_INT(App_Init(),ERR_OK);
        TEST_ASSERT_EQ_INT(board_calls,1);
        TEST_ASSERT_EQ_INT(servo_inits,1);
        TEST_ASSERT_EQ_INT(uart_inits,1);
        TEST_ASSERT_EQ_INT(debug_inits,1);
        TEST_SUMMARY();
    }
    if (argc==2 && strcmp(argv[1],"uart_fault")==0) {
        link_result=ERR_HW_FAULT;
        TEST_ASSERT_EQ_INT(App_Loop(),ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source,APP_FAULT_UART);
        TEST_ASSERT_EQ_INT(App_State_GetFault().code,ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(pwm_stops,1);
        TEST_ASSERT_EQ_INT(uart_aborts,1);
        TEST_SUMMARY();
    }
    /* Explicit permit here is test-only. Production app has no authorization source. */
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(true),ERR_OK);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR),ERR_OK);
    if (argc==2 && strcmp(argv[1],"queue_fault")==0) {
        for (int i=0;i<8;++i) { TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_INIT_DONE),ERR_OK); }
        TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST),ERR_BUSY);
        now_ms+=10U;
        TEST_ASSERT_EQ_INT(App_Loop(),ERR_INVALID_STATE);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source,APP_FAULT_STATE);
    } else if (argc==2 && strcmp(argv[1],"actuator_fault")==0) {
        TEST_ASSERT_EQ_INT(Actuator_LatchFault(ERR_TIMEOUT),ERR_OK);
        TEST_ASSERT_EQ_INT(App_Loop(),ERR_TIMEOUT);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source,APP_FAULT_ACTUATOR);
    } else {
        TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_FAULT),ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_Get(),APP_STATE_ERROR);
        TEST_ASSERT_EQ_INT(App_Loop(),ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(App_State_GetFault().source,APP_FAULT_EXTERNAL);
    }
    TEST_ASSERT_EQ_INT(App_State_Get(),APP_STATE_ERROR);
    TEST_ASSERT_EQ_INT(pwm_stops,1);
    TEST_ASSERT_EQ_INT(uart_aborts,1);
    TEST_ASSERT_EQ_INT(actuator_stops, (argc==2 && strcmp(argv[1],"actuator_fault")==0) ? 2 : 1);
    TEST_ASSERT_EQ_INT(Actuator_Enable(ACTUATOR_TYPE_MOTOR),ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_SetEnableAuthorized(true),ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Actuator_GetFault(),App_State_GetFault().code);
    App_State_Init();
    TEST_ASSERT_EQ_INT(App_State_Get(),APP_STATE_ERROR);
    TEST_SUMMARY();
}
