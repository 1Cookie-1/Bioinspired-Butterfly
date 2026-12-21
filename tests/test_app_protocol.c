#include "test_framework.h"
#include "app_link.h"
#include "bsp_uart.h"
#include "command_parser.h"
#include "servo_control.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <string.h>

static void deliver_usart2_rx(uint8_t byte)
{
    fake_uart_inject_rx(byte);
    BSP_Uart_IrqHandler();
}

static void drain_usart2_response(const char *expected, size_t debug_bytes)
{
    size_t length = strlen(expected);
    uint32_t completed = BSP_Uart_GetTxCompletedCount();
    uint32_t debug_completed = BSP_DebugUart_GetCompletedCount();
    size_t debug_done = 0U;

    for (size_t i = 0U; i < length; ++i) {
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, i);
        BSP_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, i + 1U);
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[i], (uint8_t)expected[i]);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed + i + 1U);
        BSP_Uart_TxPoll();
        if (debug_done < debug_bytes) {
            BSP_DebugUart_IrqHandler();
            ++debug_done;
            BSP_DebugUart_Poll();
        }
    }
    while (debug_done < debug_bytes) {
        BSP_DebugUart_IrqHandler();
        ++debug_done;
        BSP_DebugUart_Poll();
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, length);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed + length);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), debug_completed + debug_bytes);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
}

static void run_line(const char *input, const char *expected)
{
    size_t input_length = strlen(input);
    uint32_t base = App_Link_GetRxCount();

    fake_uart2_reset_capture();
    fake_uart1_reset_capture();
    for (size_t i = 0U; i < input_length; ++i) {
        deliver_usart2_rx((uint8_t)input[i]);
        /* 超长行超过 64 字节硬件 RX 环；按真实主循环节奏中途消费，避免替身溢出。 */
        if (((i + 1U) % 16U == 0U) && (i + 1U < input_length)) {
            ErrorCode_e mid_result = App_Link_Poll();
            TEST_ASSERT_EQ_INT(mid_result, ERR_OK);
            if (mid_result != ERR_OK) { return; }
            TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
        }
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    while (App_Link_GetRxCount() < base + input_length) {
        ErrorCode_e poll_result = App_Link_Poll();
        TEST_ASSERT_EQ_INT(poll_result, ERR_OK);
        if (poll_result != ERR_OK) {
            printf("run_line poll failed: input_len=%u rx_delta=%u tx_starts=%d "
                   "captured=%u completed=%u dropped=%u\n",
                   (unsigned)input_length, (unsigned)(App_Link_GetRxCount() - base),
                   fake_usart2_tx_start_calls, (unsigned)fake_usart2_tx_captured_count,
                   (unsigned)BSP_Uart_GetTxCompletedCount(),
                   (unsigned)BSP_Uart_GetTxDroppedCount());
            return;
        }
        TEST_ASSERT(App_Link_GetRxCount() <= base + input_length);
    }
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + input_length);

    /* Poll 后 CPU 立即返回；以下由模拟 TC 中断逐字节推进非阻塞发送队列。 */
    TEST_ASSERT(fake_usart2_tx_start_calls > 0);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)expected[0]);
    drain_usart2_response(expected, input_length);

    /* 原始 RX 字节全部保留在 USART1 调试镜像中；响应不反向进入调试镜像。 */
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, input_length);
    TEST_ASSERT(memcmp(fake_usart1_tx_captured, input, input_length) == 0);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
}

int main(void)
{
    static const struct {
        const char *input;
        const char *response;
    } cases[] = {
        {"P\n", "PONG\r\n"},
        {"P\r\n", "PONG\r\n"},
        {"S\n", "OK,PARSED\r\n"},
        {"S\r\n", "OK,PARSED\r\n"},
        {"L0\n", "OK,PARSED\r\n"},
        {"L1500\r\n", "OK,PARSED\r\n"},
        {"R2500\n", "OK,PARSED\r\n"},
        {"B4294967295\r\n", "OK,PARSED\r\n"},
        {"\n", "ERR,COMMAND\r\n"},
        {"\r\n", "ERR,COMMAND\r\n"},
        {"X\n", "ERR,COMMAND\r\n"},
        {"p\n", "ERR,COMMAND\r\n"},
        {"P1\n", "ERR,COMMAND\r\n"},
        {"L\n", "ERR,PARAM\r\n"},
        {"R1500 2000\n", "ERR,PARAM\r\n"},
        {"B12,34\n", "ERR,PARAM\r\n"},
        {"L12x\n", "ERR,PARAM\r\n"},
        {"B4294967296\n", "ERR,PARAM\r\n"},
        {"R999999999999999999999999\n", "ERR,PARAM\r\n"}
    };
    uint32_t rx_base;
    char long_line[COMMAND_PARSER_MAX_LINE_LENGTH + 4U];
    char oversized_line[84];

    fake_uart_reset();
    fake_pwm_reset();
    fake_pwm_make_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0U);

    /*
     * 多条连续合法指令一次积压在 RX 环：一次预算内逐字节解析，响应按序
     * 累积到原 USART2 非阻塞队列；同一批原始输入仍完整镜像到 USART1。
     */
    {
        static const char input[] = "P\nL1500\r\nR2500\nB1000\r\nS\n";
        static const char response[] =
            "PONG\r\nOK,PARSED\r\nOK,PARSED\r\nOK,PARSED\r\nOK,PARSED\r\n";
        uint32_t completed = BSP_Uart_GetTxCompletedCount();

        fake_uart2_reset_capture();
        fake_uart1_reset_capture();
        for (size_t i = 0U; i < strlen(input); ++i) { deliver_usart2_rx((uint8_t)input[i]); }
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
        TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), strlen(input));
        TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
        TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
        TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'P');
        TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, (uint8_t)'P');
        for (size_t i = 0U; i < strlen(response); ++i) {
            BSP_Uart_IrqHandler();
            TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, i + 1U);
            TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[i], (uint8_t)response[i]);
            if (i < strlen(input)) { BSP_DebugUart_IrqHandler(); }
            TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
        }
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, strlen(response));
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed + strlen(response));
        TEST_ASSERT(memcmp(fake_usart2_tx_captured, response, strlen(response)) == 0);
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, strlen(input));
        TEST_ASSERT(memcmp(fake_usart1_tx_captured, input, strlen(input)) == 0);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
        TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
        TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    }

    for (size_t i = 0U; i < sizeof(cases) / sizeof(cases[0]); ++i) {
        run_line(cases[i].input, cases[i].response);
    }

    /* 分片接收：三批都未到 LF 就没有响应，拆开的 CR/LF 也仅在 LF 后响应。 */
    rx_base = App_Link_GetRxCount();
    fake_uart2_reset_capture();
    fake_uart1_reset_capture();
    deliver_usart2_rx((uint8_t)'B');
    deliver_usart2_rx((uint8_t)'1');
    deliver_usart2_rx((uint8_t)'2');
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), rx_base + 3U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    deliver_usart2_rx((uint8_t)'\r');
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), rx_base + 4U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    deliver_usart2_rx((uint8_t)'\n');
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), rx_base + 5U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'O');
    drain_usart2_response("OK,PARSED\r\n", 5U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 5U);
    TEST_ASSERT(memcmp(fake_usart1_tx_captured, "B12\r\n", 5U) == 0);

    /*
     * 32 字节上限：32 个命令字符可成功解析；33 个数字字符即使数值全是 0
     * 也整行 ERR,COMMAND，并在 LF 后恢复下一条命令。80 字节超长行同理。
     */
    long_line[0] = 'L';
    for (unsigned i = 1U; i <= COMMAND_PARSER_MAX_LINE_LENGTH; ++i) {
        long_line[i] = '0';
    }
    long_line[COMMAND_PARSER_MAX_LINE_LENGTH + 1U] = '\n';
    long_line[COMMAND_PARSER_MAX_LINE_LENGTH + 2U] = '\0';
    run_line(long_line, "ERR,COMMAND\r\n");
    run_line("P\n", "PONG\r\n");
    memset(oversized_line, 'A', sizeof(oversized_line) - 2U);
    oversized_line[sizeof(oversized_line) - 2U] = '\n';
    oversized_line[sizeof(oversized_line) - 1U] = '\0';
    run_line(oversized_line, "ERR,COMMAND\r\n");
    run_line("R42\r\n", "OK,PARSED\r\n");

    /* 生产默认：即使成功解析合法 L/R/B/S，也绝不启动/写入或改变 PWM。 */
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_ever_start_mask, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);

    /* 接收硬件错误仍由原 BSP 路径返回；调试通道保持独立。 */
    fake_uart_inject_error(HAL_UART_ERROR_FE);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_SUMMARY();
}
