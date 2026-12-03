#include <assert.h>
#include <stdint.h>

#include "app_scheduler.h"
#include "app_state.h"
#include "common_time.h"

static void test_elapsed_time(void)
{
    assert(Common_Time_ElapsedMs(100U, 40U) == 60U);
    assert(Common_Time_ElapsedMs(3U, UINT32_MAX - 2U) == 6U);
    assert(Common_Time_ElapsedMs(50U, 50U) == 0U);
}

static void test_scheduler(void)
{
    App_Scheduler_t scheduler = {0U};
    App_Scheduler_Init(&scheduler, UINT32_MAX - 5U);
    assert(!App_Scheduler_Poll(&scheduler, 3U));
    assert(App_Scheduler_Poll(&scheduler, 4U));
    assert(!App_Scheduler_Poll(&scheduler, 4U));
    assert(!App_Scheduler_Poll(NULL, 20U));
    assert(!App_Scheduler_Poll(&scheduler, 9U));
    assert(App_Scheduler_Poll(&scheduler, 14U));
    assert(App_Scheduler_Poll(&scheduler, 1000U));
    assert(!App_Scheduler_Poll(&scheduler, 1000U));
    App_Scheduler_Init(NULL, 0U);
}

static void test_state_machine(void)
{
    App_StateMachine_t machine;
    App_State_Init(&machine);
    assert(machine.state == APP_STATE_INIT);
    assert(App_State_Update(NULL, APP_EVENT_INITIALIZED, false) == ERROR_INVALID_ARGUMENT);
    assert(App_State_Update(&machine, APP_EVENT_INITIALIZED, false) == ERROR_NONE);
    assert(machine.state == APP_STATE_IDLE);
    assert(App_State_Update(&machine, APP_EVENT_PREPARE, false) == ERROR_NOT_READY);
    assert(machine.state == APP_STATE_IDLE);
    assert(App_State_Update(&machine, APP_EVENT_START, true) == ERROR_INVALID_STATE);
    assert(machine.state == APP_STATE_IDLE);
    assert(App_State_Update(&machine, (App_StateEvent_t)99, true) == ERROR_INVALID_ARGUMENT);
    assert(machine.state == APP_STATE_IDLE);
    assert(App_State_Update(&machine, APP_EVENT_PREPARE, true) == ERROR_NONE);
    assert(machine.state == APP_STATE_READY);
    assert(App_State_Update(&machine, APP_EVENT_START, false) == ERROR_NOT_READY);
    assert(machine.state == APP_STATE_IDLE);
    assert(App_State_Update(&machine, APP_EVENT_PREPARE, true) == ERROR_NONE);
    assert(App_State_Update(&machine, APP_EVENT_START, true) == ERROR_NONE);
    assert(machine.state == APP_STATE_RUNNING);
    assert(App_State_Update(&machine, APP_EVENT_STOP, true) == ERROR_NONE);
    assert(machine.state == APP_STATE_IDLE);
    assert(App_State_Update(&machine, APP_EVENT_PREPARE, true) == ERROR_NONE);
    assert(App_State_Update(&machine, APP_EVENT_TICK, true) == ERROR_NONE);
    assert(machine.state == APP_STATE_READY);
    assert(App_State_Update(&machine, APP_EVENT_START, true) == ERROR_NONE);
    assert(App_State_Update(&machine, APP_EVENT_TICK, false) == ERROR_NOT_READY);
    assert(machine.state == APP_STATE_IDLE);
    assert(App_State_Update(&machine, APP_EVENT_FAULT, false) == ERROR_NONE);
    assert(machine.state == APP_STATE_ERROR);
    assert(App_State_Update(&machine, APP_EVENT_STOP, false) == ERROR_INVALID_STATE);

    machine.state = (App_State_t)99;
    assert(App_State_Update(&machine, APP_EVENT_TICK, false) == ERROR_INVALID_STATE);
    assert(machine.state == APP_STATE_ERROR);
    App_State_Init(NULL);
}

int main(void)
{
    test_elapsed_time();
    test_scheduler();
    test_state_machine();
    return 0;
}
