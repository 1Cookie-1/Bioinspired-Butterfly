#include "test_framework.h"
#include "app_link.h"
#include "bsp_uart.h"
#include "command_parser.h"
#include "servo_control.h"
#include "wing_control.h"
#include "response_resources.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>

static uint16_t next_id;

static void deliver(const char *text)
{
    for (size_t i = 0U; text[i] != '\0'; ++i) {
        fake_uart_inject_rx((uint8_t)text[i]);
        BSP_Uart_IrqHandler();
    }
}

static void deliver_bounded(const char *text)
{
    size_t length = strlen(text);
    for (size_t i = 0U; i < length; ++i) {
        fake_uart_inject_rx((uint8_t)text[i]);
        BSP_Uart_IrqHandler();
        if (((i + 1U) % 16U == 0U) && i + 1U < length) {
            TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
        }
    }
}

static void expect(const char *text)
{
    size_t length = strlen(text);
    size_t already = fake_usart2_tx_captured_count;
    TEST_ASSERT(already <= length);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, text, already) == 0);
    while (fake_usart2_tx_captured_count < length
           && huart2.gState == FAKE_UART_STATE_BUSY_TX) {
        BSP_Uart_IrqHandler();
        if (fake_usart2_tx_captured_count < length) { BSP_Uart_TxPoll(); }
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, length);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, text, length) == 0);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    fake_uart2_reset_capture();
}

static void command_rejected(const char *input, unsigned id)
{
    char expected[64];
    deliver_bounded(input);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "REJECTED,%u,UNCONFIGURED\r\n", id);
    expect(expected);
}

int main(void)
{
    static const char *const malformed[] = {
        "\n", "\r\n", "X\n", "p\n", "P1\n", "L\n", "R1500 2000\n",
        "B12,34\n", "L12x\n", "B4294967296\n", "R999999999999999999999999\n"
    };
    static const char *const bad_commands[] = {
        "ERR,COMMAND\r\n", "ERR,COMMAND\r\n", "ERR,COMMAND\r\n", "ERR,COMMAND\r\n",
        "ERR,COMMAND\r\n", "ERR,PARAM\r\n", "ERR,PARAM\r\n", "ERR,PARAM\r\n",
        "ERR,PARAM\r\n", "ERR,PARAM\r\n", "ERR,PARAM\r\n"
    };
    char expected[64];
    char long_line[COMMAND_PARSER_MAX_LINE_LENGTH + 4U];
    uint32_t base;

    fake_uart_reset();
    fake_pwm_reset();
    fake_pwm_make_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    App_Link_Init();
    next_id = 1U;
    fake_uart2_reset_capture();
    fake_uart1_reset_capture();

    /* P不变；S在安全范围未配置时仍真实停止并返回自己的事务结果。 */
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect("PONG\r\n");
    deliver("S\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "STOPPED,%u\r\n", next_id++);
    expect(expected);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);

    /* 生产默认禁用：合法数字只证明语法，一律明确拒绝且不写/启动PWM。 */
    command_rejected("L0\n", next_id++);
    command_rejected("L1500\r\n", next_id++);
    command_rejected("R2500\n", next_id++);
    command_rejected("B4294967295\r\n", next_id++);
    command_rejected("START\n", next_id++);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_ever_start_mask, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);

    for (size_t i = 0U; i < sizeof(malformed) / sizeof(malformed[0]); ++i) {
        deliver(malformed[i]);
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
        expect(bad_commands[i]);
    }
    TEST_ASSERT_EQ_INT(next_id, 7U);

    /* 32字符边界仍合法并被明确拒绝；33字符整行ERR,COMMAND，LF后恢复。 */
    long_line[0] = 'L';
    for (unsigned i = 1U; i < COMMAND_PARSER_MAX_LINE_LENGTH; ++i) { long_line[i] = '0'; }
    long_line[COMMAND_PARSER_MAX_LINE_LENGTH] = '\n';
    long_line[COMMAND_PARSER_MAX_LINE_LENGTH + 1U] = '\0';
    command_rejected(long_line, next_id++);
    {
        char oversized[84];
        memset(oversized, 'A', sizeof(oversized) - 2U);
        oversized[sizeof(oversized) - 2U] = '\n';
        oversized[sizeof(oversized) - 1U] = '\0';
        deliver("L0000000000"); /* partial line stays in parser, no response */
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
        TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
        /* Parser recovery is covered separately; send a fresh valid line now. */
        deliver("\r\n");
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
        snprintf(expected, sizeof(expected), "REJECTED,%u,UNCONFIGURED\r\n", next_id++);
        expect(expected);
        deliver_bounded(oversized);
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
        expect("ERR,COMMAND\r\n");
    }

    /* 分片输入：LF前无响应，LF后只有一条；调试镜像保留原始分片。 */
    fake_uart2_reset_capture();
    base = App_Link_GetRxCount();
    deliver("B");
    deliver("1");
    deliver("2");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    deliver("\r");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    deliver("\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "REJECTED,%u,UNCONFIGURED\r\n", next_id++);
    expect(expected);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + 5U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);

    /* RX错误仍由原BSP返回；调试通道不被USART2响应错误连带。 */
    fake_uart_inject_error(HAL_UART_ERROR_FE);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_SUMMARY();
}
