/**
 * @file    test_error_code.c
 * @brief   Common/error_code 的 PC 端单元测试。
 */
#include "test_framework.h"
#include "error_code.h"

static void test_known_names(void)
{
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_OK), "OK");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_NULL_PTR), "NULL_PTR");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_INVALID_PARAM), "INVALID_PARAM");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_INVALID_STATE), "INVALID_STATE");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_NOT_FOUND), "NOT_FOUND");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_NOT_SUPPORTED), "NOT_SUPPORTED");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_TIMEOUT), "TIMEOUT");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_BUSY), "BUSY");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_HW_FAULT), "HW_FAULT");
    TEST_ASSERT_EQ_STR(ErrorCode_Name(ERR_UNKNOWN), "UNKNOWN");
}

static void test_unknown_name(void)
{
    TEST_ASSERT_EQ_STR(ErrorCode_Name((ErrorCode_e)9999), "UNKNOWN");
    TEST_ASSERT_EQ_STR(ErrorCode_Name((ErrorCode_e)(-1)), "UNKNOWN");
}

static void test_ok_is_zero(void)
{
    TEST_ASSERT_EQ_INT((int)ERR_OK, 0);
}

int main(void)
{
    TEST_RUN(test_known_names);
    TEST_RUN(test_unknown_name);
    TEST_RUN(test_ok_is_zero);
    TEST_SUMMARY();
}
