#include "test_framework.h"
#include "app_scheduler.h"
#include "app_state.h"
#include "bsp_gpio.h"
#include "bsp_time.h"
#include "app_config.h"
#include <stdbool.h>

static TimeMs_t now_ms;
static bool key_pressed;
static int key_reads, led_on, led_off, updates, starts, stops;
static App_State_e state;
static ErrorCode_e update_result, post_result;
static int faults;
TimeMs_t BSP_Time_GetMs(void) { return now_ms; }
bool BSP_Key_IsPressed(void) { ++key_reads; return key_pressed; }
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
ErrorCode_e App_State_PostEvent(App_Event_e event)
{
    if (event==APP_EVENT_START_REQUEST) { ++starts; }
    if (event==APP_EVENT_STOP_REQUEST) { ++stops; }
    return post_result;
}

static void reset_at(TimeMs_t time, bool pressed)
{
    now_ms=time; key_pressed=pressed; state=APP_STATE_IDLE;
    update_result=post_result=ERR_OK; updates=starts=stops=faults=0;
    key_reads=led_on=led_off=0;
    TEST_ASSERT_EQ_INT(App_Scheduler_Init(), ERR_OK);
}
static void advance(TimeMs_t delta)
{
    now_ms += delta;
    TEST_ASSERT_EQ_INT(App_Scheduler_Run(), ERR_OK);
}
static void scans(unsigned count)
{
    for (unsigned i=0;i<count;++i) { advance(APP_KEY_SCAN_PERIOD_MS); }
}
static void test_periods_and_no_catchup(void)
{
    TEST_ASSERT_EQ_INT(App_Scheduler_Run(), ERR_INVALID_STATE); /* before init */
    reset_at(100U,false);
    TEST_ASSERT_EQ_INT(key_reads,1);
    TEST_ASSERT_EQ_INT(led_off,1);
    advance(0);
    TEST_ASSERT_EQ_INT(key_reads,1);
    advance(APP_STATE_PERIOD_MS-1U);
    TEST_ASSERT_EQ_INT(updates,0);
    advance(1);
    TEST_ASSERT_EQ_INT(updates,1);
    TEST_ASSERT_EQ_INT(key_reads,2);
    advance(5000U);
    TEST_ASSERT_EQ_INT(updates,2);
    TEST_ASSERT_EQ_INT(key_reads,3);
    TEST_ASSERT_EQ_INT(led_on,1);
    advance(0);
    TEST_ASSERT_EQ_INT(updates,2); /* same timestamp cannot replay backlog */
}
static void test_tick_and_debounce_wrap(void)
{
    reset_at(UINT32_MAX-14U,false);
    scans(3); /* stable release over wrap */
    TEST_ASSERT_EQ_INT(updates,3);
    key_pressed=true; scans(4);
    TEST_ASSERT_EQ_INT(starts,1);
    scans(10);
    TEST_ASSERT_EQ_INT(starts,1);
    /* Candidate press itself spans uint32 wrap. */
    reset_at(UINT32_MAX-54U,false);
    scans(3); key_pressed=true; scans(4);
    TEST_ASSERT_EQ_INT(starts,1);
}
static void test_debounce_and_startup_hold(void)
{
    reset_at(0,true);
    scans(8);
    TEST_ASSERT_EQ_INT(starts,0);
    key_pressed=false; scans(1);
    key_pressed=true; scans(1); /* release bounce at startup must not arm */
    scans(5);
    TEST_ASSERT_EQ_INT(starts,0);
    key_pressed=false; scans(4); /* stable release */
    for (int i=0;i<6;++i) { key_pressed=!key_pressed; scans(1); }
    TEST_ASSERT_EQ_INT(starts,0);
    key_pressed=true; scans(3);
    TEST_ASSERT_EQ_INT(starts,0);
    scans(1);
    TEST_ASSERT_EQ_INT(starts,1);
    scans(30);
    TEST_ASSERT_EQ_INT(starts,1); /* holding cannot repeat */
    key_pressed=false; scans(2); key_pressed=true; scans(5);
    TEST_ASSERT_EQ_INT(starts,1); /* short release cannot rearm */
    key_pressed=false; scans(4); state=APP_STATE_RUNNING;
    key_pressed=true; scans(4);
    TEST_ASSERT_EQ_INT(stops,1);
    key_pressed=false; scans(4); state=APP_STATE_ERROR;
    key_pressed=true; scans(4);
    TEST_ASSERT_EQ_INT(starts,1);
    TEST_ASSERT_EQ_INT(stops,1); /* fault ignores key */
}
static void test_errors_propagate(void)
{
    reset_at(0,false);
    update_result=ERR_INVALID_STATE; now_ms=10;
    TEST_ASSERT_EQ_INT(App_Scheduler_Run(),ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(faults,1);
    TEST_ASSERT_EQ_INT(key_reads,1); /* return before key/LED work */
    reset_at(0,false); scans(3);
    key_pressed=true; scans(3); post_result=ERR_BUSY; now_ms+=10;
    TEST_ASSERT_EQ_INT(App_Scheduler_Run(),ERR_BUSY);
    TEST_ASSERT_EQ_INT(starts,1); /* caller must fault rather than silently lose event */
}
int main(void)
{
    TEST_RUN(test_periods_and_no_catchup);
    TEST_RUN(test_tick_and_debounce_wrap);
    TEST_RUN(test_debounce_and_startup_hold);
    TEST_RUN(test_errors_propagate);
    TEST_SUMMARY();
}
