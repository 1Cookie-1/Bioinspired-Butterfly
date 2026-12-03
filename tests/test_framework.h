/**
 * @file    test_framework.h
 * @brief   极简 PC 端单元测试框架（无外部依赖，无动态内存）。
 *          每个测试文件包含本头文件，并提供自己的 main()。
 *          main() 末尾调用 TEST_SUMMARY() 返回 0（全部通过）/ 1（有失败）。
 */
#ifndef TEST_FRAMEWORK_H
#define TEST_FRAMEWORK_H

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <inttypes.h>

static int g_asserts   = 0;
static int g_failures  = 0;

/** 断言条件为真 */
#define TEST_ASSERT(cond) do { \
    ++g_asserts; \
    if (!(cond)) { \
        ++g_failures; \
        printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
    } \
} while (0)

/** 断言两个整数相等 */
#define TEST_ASSERT_EQ_INT(a, b) do { \
    ++g_asserts; \
    int64_t _a = (int64_t)(a); \
    int64_t _b = (int64_t)(b); \
    if (_a != _b) { \
        ++g_failures; \
        printf("FAIL %s:%d: %s == %s  (%" PRId64 " != %" PRId64 ")\n", \
               __FILE__, __LINE__, #a, #b, _a, _b); \
    } \
} while (0)

/** 断言两个字符串相等 */
#define TEST_ASSERT_EQ_STR(a, b) do { \
    ++g_asserts; \
    const char *_a = (a); \
    const char *_b = (b); \
    if (_a == NULL || _b == NULL || strcmp(_a, _b) != 0) { \
        ++g_failures; \
        printf("FAIL %s:%d: %s == %s  (\"%s\" != \"%s\")\n", \
               __FILE__, __LINE__, #a, #b, \
               (_a ? _a : "(null)"), (_b ? _b : "(null)")); \
    } \
} while (0)

/** 运行一个测试函数 */
#define TEST_RUN(test_fn) do { \
    printf("RUN  %s\n", #test_fn); \
    (test_fn)(); \
} while (0)

/** 输出汇总并返回退出码：0 通过，1 有失败 */
#define TEST_SUMMARY() do { \
    printf("----- asserts=%d failures=%d -----\n", g_asserts, g_failures); \
    return (g_failures == 0) ? 0 : 1; \
} while (0)

#endif /* TEST_FRAMEWORK_H */
