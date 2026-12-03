/**
 * @file    test_app_state.c
 * @brief   Application/app_state 状态机的 PC 端单元测试。
 */
#include "test_framework.h"
#include "app_state.h"

static void test_normal_flow(void)
{
    App_State_Init();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_INIT);

    /* INIT -> IDLE */
    App_State_PostEvent(APP_EVENT_INIT_DONE);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_IDLE);

    /* IDLE -> READY */
    App_State_PostEvent(APP_EVENT_START_REQUEST);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_READY);

    /* READY -> RUNNING */
    App_State_PostEvent(APP_EVENT_START_REQUEST);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_RUNNING);

    /* RUNNING -> IDLE（停止即回到安全待机） */
    App_State_PostEvent(APP_EVENT_STOP_REQUEST);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_IDLE);
}

static void test_fault_latched(void)
{
    App_State_Init();
    App_State_PostEvent(APP_EVENT_INIT_DONE);
    App_State_Update();                 /* IDLE */
    App_State_PostEvent(APP_EVENT_START_REQUEST);
    App_State_Update();                 /* READY */

    /* READY -> ERROR */
    App_State_PostEvent(APP_EVENT_FAULT);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_ERROR);

    /* 故障锁存：任何事件（启动/停止/初始化完成）都不能清除 ERROR */
    App_State_PostEvent(APP_EVENT_START_REQUEST);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_ERROR);
    App_State_PostEvent(APP_EVENT_STOP_REQUEST);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_ERROR);
    App_State_PostEvent(APP_EVENT_INIT_DONE);
    App_State_Update();
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_ERROR);
}

static void test_invalid_transition_ignored(void)
{
    App_State_Init();
    App_State_PostEvent(APP_EVENT_INIT_DONE);
    App_State_Update();                 /* IDLE */

    /* IDLE 下 STOP_REQUEST 为非法迁移，状态应保持不变 */
    App_State_PostEvent(APP_EVENT_STOP_REQUEST);
    TEST_ASSERT_EQ_INT((int)App_State_Update(), (int)ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT((int)App_State_Get(), (int)APP_STATE_IDLE);
}

static void test_invalid_event_param(void)
{
    App_State_Init();
    TEST_ASSERT_EQ_INT((int)App_State_PostEvent(APP_EVENT_NONE), (int)ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT((int)App_State_PostEvent((App_Event_e)(APP_EVENT_COUNT + 1)),
                       (int)ERR_INVALID_PARAM);
}

static void test_queue_overflow(void)
{
    int i;
    App_State_Init();
    /* 队列容量为 8，投递 8 个应成功，第 9 个应返回 ERR_BUSY */
    for (i = 0; i < 8; ++i) {
        TEST_ASSERT_EQ_INT((int)App_State_PostEvent(APP_EVENT_INIT_DONE), (int)ERR_OK);
    }
    TEST_ASSERT_EQ_INT((int)App_State_PostEvent(APP_EVENT_INIT_DONE), (int)ERR_BUSY);
}

static void test_state_name(void)
{
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_INIT), "INIT");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_IDLE), "IDLE");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_READY), "READY");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_RUNNING), "RUNNING");
    TEST_ASSERT_EQ_STR(App_State_Name(APP_STATE_ERROR), "ERROR");
}

int main(void)
{
    TEST_RUN(test_normal_flow);
    TEST_RUN(test_fault_latched);
    TEST_RUN(test_invalid_transition_ignored);
    TEST_RUN(test_invalid_event_param);
    TEST_RUN(test_queue_overflow);
    TEST_RUN(test_state_name);
    TEST_SUMMARY();
}
