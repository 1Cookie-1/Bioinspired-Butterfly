#include "test_framework.h"
/* Include implementation only in this target to inject corrupt states without a production reset/setter API. */
#include "../Application/app_state.c"

static void step(App_Event_e event, App_State_e expected)
{
    TEST_ASSERT_EQ_INT(App_State_PostEvent(event), ERR_OK);
    TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_State_Get(), expected);
}

static void normal(void)
{
    App_State_Init();
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_INIT);
    TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK);
    step(APP_EVENT_INIT_DONE, APP_STATE_IDLE);
    step(APP_EVENT_STOP_REQUEST, APP_STATE_IDLE);
    step(APP_EVENT_START_REQUEST, APP_STATE_READY);
    App_State_Init(); /* repeated init must not reset state */
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_READY);
    step(APP_EVENT_STOP_REQUEST, APP_STATE_IDLE);
    step(APP_EVENT_START_REQUEST, APP_STATE_READY);
    step(APP_EVENT_START_REQUEST, APP_STATE_RUNNING);
    step(APP_EVENT_STOP_REQUEST, APP_STATE_IDLE);
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_INIT), "INIT");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_IDLE), "IDLE");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_READY), "READY");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_RUNNING), "RUNNING");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_ERROR), "ERROR");
    TEST_ASSERT_EQ_STR(App_State_Name((App_State_e)-1), "UNKNOWN");
}

static void fault(void)
{
    App_State_Init();
    for (int i=0;i<8;++i) { TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_INIT_DONE), ERR_OK); }
    App_State_LatchFault(APP_FAULT_TIME_INIT, ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR); /* synchronous even when full */
    TEST_ASSERT_EQ_INT(s_count, 0);
    App_State_LatchFault(APP_FAULT_PWM_INIT, ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_FAULT), ERR_OK);
    for (int i=APP_EVENT_INIT_DONE;i<APP_EVENT_FAULT;++i) {
        (void)App_State_PostEvent((App_Event_e)i);
        TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
    }
    App_State_Init();
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
    TEST_ASSERT_EQ_INT(App_State_GetFault().source, APP_FAULT_TIME_INIT);
    TEST_ASSERT_EQ_INT(App_State_GetFault().code, ERR_TIMEOUT);
}

static void invalid(void)
{
    App_State_Init();
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_NONE), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_COUNT), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(App_State_PostEvent((App_Event_e)-1), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST), ERR_OK);
    TEST_ASSERT_EQ_INT(App_State_Update(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_INIT);
    s_state=(App_State_e)-1;
    TEST_ASSERT_EQ_INT(App_State_Update(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
    TEST_ASSERT_EQ_INT(App_State_GetFault().source, APP_FAULT_STATE);
    TEST_ASSERT_EQ_INT(App_State_GetFault().code, ERR_INVALID_STATE);
    s_state=APP_STATE_COUNT;
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_INIT_DONE), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
}

static void queue(void)
{
    App_State_Init();
    step(APP_EVENT_INIT_DONE, APP_STATE_IDLE);
    /* Repeatedly wrap FIFO indices while consuming in FIFO order. */
    for (int round=0;round<6;++round) {
        TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST), ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST), ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_READY);
        TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_RUNNING);
        step(APP_EVENT_STOP_REQUEST, APP_STATE_IDLE);
    }
    /* Fill/drain ordinary events repeatedly without STOP resetting queue indices. */
    for (int round=0;round<3;++round) {
        for (int i=0;i<7;++i) { TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_INIT_DONE), ERR_OK); }
        for (int i=0;i<7;++i) { TEST_ASSERT_EQ_INT(App_State_Update(), ERR_INVALID_STATE); }
        TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK);
        TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_IDLE);
    }
    for (int i=0;i<8;++i) { TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST), ERR_OK); }
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST), ERR_BUSY);
    TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK); /* pop one from full */
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST), ERR_OK);
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_STOP_REQUEST), ERR_OK);
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_START_REQUEST), ERR_BUSY); /* stop wins */
    TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_IDLE);
    TEST_ASSERT_EQ_INT(App_State_Update(), ERR_OK); /* stale starts discarded */
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_IDLE);
    for (int i=0;i<8;++i) { (void)App_State_PostEvent(APP_EVENT_START_REQUEST); }
    TEST_ASSERT_EQ_INT(App_State_PostEvent(APP_EVENT_FAULT), ERR_OK);
    TEST_ASSERT_EQ_INT(App_State_Get(), APP_STATE_ERROR);
}

static void matrix(void)
{
    /* Exhaust all 5 states x 4 events. Corruption injection is test-only. */
    const App_State_e states[5][4] = {
        {APP_STATE_IDLE, APP_STATE_INIT, APP_STATE_INIT, APP_STATE_ERROR},
        {APP_STATE_IDLE, APP_STATE_READY, APP_STATE_IDLE, APP_STATE_ERROR},
        {APP_STATE_READY, APP_STATE_RUNNING, APP_STATE_IDLE, APP_STATE_ERROR},
        {APP_STATE_RUNNING, APP_STATE_RUNNING, APP_STATE_IDLE, APP_STATE_ERROR},
        {APP_STATE_ERROR, APP_STATE_ERROR, APP_STATE_ERROR, APP_STATE_ERROR}
    };
    const ErrorCode_e results[5][4] = {
        {ERR_OK, ERR_INVALID_STATE, ERR_OK, ERR_OK},
        {ERR_INVALID_STATE, ERR_OK, ERR_OK, ERR_OK},
        {ERR_INVALID_STATE, ERR_OK, ERR_OK, ERR_OK},
        {ERR_INVALID_STATE, ERR_INVALID_STATE, ERR_OK, ERR_OK},
        {ERR_INVALID_STATE, ERR_INVALID_STATE, ERR_OK, ERR_OK}
    };
    for (int st=0; st<APP_STATE_COUNT; ++st) {
        for (int ev=APP_EVENT_INIT_DONE; ev<APP_EVENT_COUNT; ++ev) {
            s_state=(App_State_e)st; s_fault=(App_Fault_t){0}; clear_queue(); s_stop_pending=false;
            ErrorCode_e result=App_State_PostEvent((App_Event_e)ev);
            if (result==ERR_OK) { result=App_State_Update(); }
            TEST_ASSERT_EQ_INT(result, results[st][ev-1]);
            TEST_ASSERT_EQ_INT(App_State_Get(), states[st][ev-1]);
        }
    }
}

int main(int argc, char **argv)
{
    if (argc != 2) { TEST_ASSERT(false); TEST_SUMMARY(); }
    if (strcmp(argv[1],"normal")==0) { normal(); }
    else if (strcmp(argv[1],"fault")==0) { fault(); }
    else if (strcmp(argv[1],"invalid")==0) { invalid(); }
    else if (strcmp(argv[1],"queue")==0) { queue(); }
    else if (strcmp(argv[1],"matrix")==0) { matrix(); }
    else { TEST_ASSERT(false); }
    TEST_SUMMARY();
}
