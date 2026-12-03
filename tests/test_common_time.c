/**
 * @file    test_common_time.c
 * @brief   Common/common_time 时间差（含 32 位回绕）的 PC 端单元测试。
 */
#include "test_framework.h"
#include "common_time.h"
#include <stdint.h>

static void test_normal(void)
{
    TEST_ASSERT_EQ_INT((int)Common_Time_ElapsedMs(100U, 40U), 60);
    TEST_ASSERT_EQ_INT((int)Common_Time_ElapsedMs(50U, 50U), 0);
}

static void test_wrap(void)
{
    /* 跨越 uint32 回绕：since 接近上限，now 已回绕到小值 */
    TEST_ASSERT_EQ_INT((int)Common_Time_ElapsedMs(3U, UINT32_MAX - 2U), 6);
    TEST_ASSERT_EQ_INT((int)Common_Time_ElapsedMs(0U, UINT32_MAX), 1);
}

static void test_large_interval(void)
{
    TEST_ASSERT_EQ_INT((int)Common_Time_ElapsedMs(0x7FFFFFFFU, 0U), (int)0x7FFFFFFF);
    TEST_ASSERT(Common_Time_ElapsedMs(UINT32_MAX, 0U) == UINT32_MAX);
    TEST_ASSERT(Common_Time_ElapsedMs(0U, 1U) == UINT32_MAX);
    TEST_ASSERT(Common_Time_ElapsedMs(UINT32_MAX, UINT32_MAX) == 0U);
    TEST_ASSERT(Common_Time_ElapsedMs(0U, 0U) == 0U);
    TEST_ASSERT(Common_Time_ElapsedMs(0x80000000U, 0U) == 0x80000000U);
}

int main(void)
{
    TEST_RUN(test_normal);
    TEST_RUN(test_wrap);
    TEST_RUN(test_large_interval);
    TEST_SUMMARY();
}
