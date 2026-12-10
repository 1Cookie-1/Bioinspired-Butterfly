#include "test_framework.h"
#include "app_scheduler.h"
#include "app_state.h"
#include "bsp_gpio.h"
#include "bsp_time.h"
#include "app_config.h"

static TimeMs_t now_ms;
static int led_on, led_off, updates;
static App_State_e state;
static ErrorCode_e update_result;
static int faults;
TimeMs_t BSP_Time_GetMs(void) { return now_ms; }
void BSP_Led_On(void) { ++led_on; }
void BSP_Led_Off(void) { ++led_off; }
App_State_e App_State_Get(void) { return state; }
ErrorCode_e App_State_Update(void) { ++updates; return update_result; }
void App_State_LatchFault(App_FaultSource_e source, ErrorCode_e code)
{
    TEST_ASSERT_EQ_INT(source, APP_FAULT_STATE);
    TEST_ASSERT_EQ_INT(code, update_result);
    ++faults; state=APP_STATE_ERROR;
}

static void reset_at(TimeMs_t time)
{
    now_ms=time; state=APP_STATE_IDLE;
    update_result=ERR_OK; updates=faults=0;
    led_on=led_off=0;
    TEST_ASSERT_EQ_INT(App_Scheduler_Init(), ERR_OK);
}
static void advance(TimeMs_t delta)
{
    now_ms += delta;
    TEST_ASSERT_EQ_INT(App_Scheduler_Run(), ERR_OK);
}
static void ticks(unsigned count)
{
    for (unsigned i=0;i<count;++i) { advance(APP_LED_PERIOD_MS); }
}

static void test_run_before_init(void)
{
    TEST_ASSERT_EQ_INT(App_Scheduler_Run(), ERR_INVALID_STATE);
}

static void test_init_led_off(void)
{
    reset_at(100U);
    TEST_ASSERT_EQ_INT(led_off,1);
    TEST_ASSERT_EQ_INT(led_on,0);
    TEST_ASSERT_EQ_INT(updates,0);
}

static void test_periods_and_no_catchup(void)
{
    reset_at(100U);
    advance(0);
    TEST_ASSERT_EQ_INT(updates,0);
    advance(APP_STATE_PERIOD_MS-1U);
    TEST_ASSERT_EQ_INT(updates,0);
    advance(1U);
    TEST_ASSERT_EQ_INT(updates,1);
    advance(5000U);
    TEST_ASSERT_EQ_INT(updates,2);
    advance(0);
    TEST_ASSERT_EQ_INT(updates,2);
}

static void test_led_heartbeat(void)
{
    reset_at(0U);
    TEST_ASSERT_EQ_INT(led_off,1); /* init turns LED off */
    ticks(49);
    TEST_ASSERT_EQ_INT(led_on,0);  /* 490ms: heartbeat half-period 500ms not reached */
    ticks(1);
    TEST_ASSERT_EQ_INT(led_on,1);  /* 500ms: first toggle */
    ticks(49);
    TEST_ASSERT_EQ_INT(led_on,1);
    ticks(1);
    TEST_ASSERT_EQ_INT(led_on,1);  /* 1000ms: toggle off, on-counter unchanged */
    TEST_ASSERT_EQ_INT(led_off,2);
}

static void test_led_ready_solid_on(void)
{
    reset_at(0U);
    state=APP_STATE_READY;
    ticks(1);
    TEST_ASSERT_EQ_INT(led_on,1);
    ticks(5);
    TEST_ASSERT_EQ_INT(led_on,6); /* READY keeps LED on every LED task */
}

static void test_led_fault_fast_blink(void)
{
    reset_at(0U);
    state=APP_STATE_RUNNING;
    ticks(9);
    TEST_ASSERT_EQ_INT(led_on,0);
    ticks(1);
    TEST_ASSERT_EQ_INT(led_on,1); /* 100ms fast blink */
    ticks(9);
    TEST_ASSERT_EQ_INT(led_on,1); /* 190ms: not yet off */
    ticks(1);
    TEST_ASSERT_EQ_INT(led_off,2); /* 200ms: toggle off */
}

static void test_error_propagates_before_led(void)
{
    reset_at(0U);
    update_result=ERR_INVALID_STATE; now_ms=10U;
    TEST_ASSERT_EQ_INT(App_Scheduler_Run(),ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(faults,1);
    TEST_ASSERT_EQ_INT(led_on,0); /* returns before LED work */
}

int main(void)
{
    TEST_RUN(test_run_before_init);
    TEST_RUN(test_init_led_off);
    TEST_RUN(test_periods_and_no_catchup);
    TEST_RUN(test_led_heartbeat);
    TEST_RUN(test_led_ready_solid_on);
    TEST_RUN(test_led_fault_fast_blink);
    TEST_RUN(test_error_propagates_before_led);
    TEST_SUMMARY();
}
