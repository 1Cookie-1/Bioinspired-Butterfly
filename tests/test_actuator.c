/**
 * @file    test_actuator.c
 * @brief   Modules/actuator 通用执行器接口的 PC 端单元测试。
 */
#include "test_framework.h"
#include "actuator.h"
#include <stddef.h>

/* ---- 测试用假驱动 ---- */
static int g_init_calls  = 0;
static int g_enable_calls = 0;
static int g_stop_calls  = 0;
static int g_target_calls = 0;
static int32_t g_last_target = 0;

static ErrorCode_e fake_init(void *cfg)
{
    (void)cfg;
    ++g_init_calls;
    return ERR_OK;
}
static ErrorCode_e fake_enable(void) { ++g_enable_calls; return ERR_OK; }
static ErrorCode_e fake_stop(void)    { ++g_stop_calls;  return ERR_OK; }
static ErrorCode_e fake_set_target(int32_t target)
{
    ++g_target_calls;
    g_last_target = target;
    return ERR_OK;
}

static void reset_fake(void)
{
    g_init_calls = 0;
    g_enable_calls = 0;
    g_stop_calls = 0;
    g_target_calls = 0;
    g_last_target = 0;
}

static void test_register_validation(void)
{
    Actuator_Driver_t d;
    d.init = fake_init; d.enable = fake_enable;
    d.stop = fake_stop; d.set_target = fake_set_target;

    TEST_ASSERT_EQ_INT((int)Actuator_Register(ACTUATOR_TYPE_NONE, &d), (int)ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT((int)Actuator_Register((Actuator_Type_e)(ACTUATOR_TYPE_COUNT + 1), &d),
                       (int)ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT((int)Actuator_Register(ACTUATOR_TYPE_MOTOR, NULL), (int)ERR_NULL_PTR);
    TEST_ASSERT_EQ_INT((int)Actuator_Register(ACTUATOR_TYPE_MOTOR, &d), (int)ERR_OK);
}

static void test_unregistered_not_found(void)
{
    TEST_ASSERT_EQ_INT((int)Actuator_Init(ACTUATOR_TYPE_SERVO, NULL), (int)ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT((int)Actuator_Enable(ACTUATOR_TYPE_SERVO), (int)ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT((int)Actuator_Stop(ACTUATOR_TYPE_SERVO), (int)ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT((int)Actuator_SetTarget(ACTUATOR_TYPE_SERVO, 10), (int)ERR_NOT_FOUND);
}

static void test_dispatch(void)
{
    Actuator_Driver_t d;
    d.init = fake_init; d.enable = fake_enable;
    d.stop = fake_stop; d.set_target = fake_set_target;

    reset_fake();
    Actuator_Register(ACTUATOR_TYPE_MOTOR, &d);

    TEST_ASSERT_EQ_INT((int)Actuator_Init(ACTUATOR_TYPE_MOTOR, NULL), (int)ERR_OK);
    TEST_ASSERT_EQ_INT((int)Actuator_Enable(ACTUATOR_TYPE_MOTOR), (int)ERR_OK);
    TEST_ASSERT_EQ_INT((int)Actuator_SetTarget(ACTUATOR_TYPE_MOTOR, 1234), (int)ERR_OK);
    TEST_ASSERT_EQ_INT((int)Actuator_Stop(ACTUATOR_TYPE_MOTOR), (int)ERR_OK);

    TEST_ASSERT_EQ_INT(g_init_calls, 1);
    TEST_ASSERT_EQ_INT(g_enable_calls, 1);
    TEST_ASSERT_EQ_INT(g_stop_calls, 1);
    TEST_ASSERT_EQ_INT(g_target_calls, 1);
    TEST_ASSERT_EQ_INT((int)g_last_target, 1234);
}

static void test_missing_function_not_supported(void)
{
    Actuator_Driver_t d;
    d.init = NULL; d.enable = NULL; d.stop = NULL; d.set_target = NULL;
    Actuator_Register(ACTUATOR_TYPE_MOTOR, &d);

    TEST_ASSERT_EQ_INT((int)Actuator_Init(ACTUATOR_TYPE_MOTOR, NULL), (int)ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT((int)Actuator_Enable(ACTUATOR_TYPE_MOTOR), (int)ERR_NOT_SUPPORTED);
}

int main(void)
{
    TEST_RUN(test_register_validation);
    TEST_RUN(test_unregistered_not_found);
    TEST_RUN(test_dispatch);
    TEST_RUN(test_missing_function_not_supported);
    TEST_SUMMARY();
}
