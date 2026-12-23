#include "test_framework.h"
#include "app_link.h"
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"

static void complete_one_debug_byte(void)
{
    BSP_DebugUart_IrqHandler();
}

int main(void)
{
    static const uint8_t fifo_bytes[] = {
        0x00U, 0x7FU, 0x80U, 0xFFU, (uint8_t)'A', (uint8_t)'\r', (uint8_t)'\n', 0x5AU
    };
    uint32_t completed;

    /* Void MX wrapper runs HAL init; non-READY postcondition rejects startup. */
    fake_uart_reset();
    fake_debug_init_result = HAL_ERROR;
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart1_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_hal_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enable_calls, 0);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    BSP_DebugUart_WriteByte(0x41U);
    BSP_DebugUart_Poll();
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 1U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);

    /* 重试成功：MX USART1 初始化、运行时配置 NVIC 2/0、最后使能；重复调用幂等。 */
    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart1_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_hal_init_calls, 1);
    TEST_ASSERT_EQ_INT(huart1.Instance, USART1);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_clear_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enable_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_last_preempt_priority, 2U);
    TEST_ASSERT_EQ_INT(fake_usart1_last_sub_priority, 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart1_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enable_calls, 1);

    /*
     * FIFO：第一次写立即启动 HAL 单字节 IT，其余按序排队。
     * 在活动字节完成前继续写入，HAL 的缓冲区指针/内容必须保持不变。
     */
    BSP_DebugUart_WriteByte(fifo_bytes[0]);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(huart1.gState, FAKE_UART_STATE_BUSY_TX);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, fifo_bytes[0]);
    for (unsigned i = 1U; i < sizeof(fifo_bytes); ++i) {
        BSP_DebugUart_WriteByte(fifo_bytes[i]);
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, fifo_bytes[0]);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), 0U);

    for (unsigned i = 0U; i < sizeof(fifo_bytes); ++i) {
        complete_one_debug_byte();
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, i + 1U);
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[i], fifo_bytes[i]);
        TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), i + 1U);
        if (i + 1U < sizeof(fifo_bytes)) {
            BSP_DebugUart_Poll();
            TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, i + 2U);
            TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, fifo_bytes[i + 1U]);
        }
    }
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), sizeof(fifo_bytes));
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(huart1.gState, FAKE_UART_STATE_READY);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);

    /*
     * HAL_BUSY：不消耗队首、不锁存致命错误；下一轮重试仍发送原值。
     * 成功启动 A5 后写入 5A，只入队，不能覆盖正在发送的 A5。
     */
    completed = BSP_DebugUart_GetCompletedCount();
    fake_uart1_reset_capture();
    fake_usart1_force_busy_remaining = 1;
    BSP_DebugUart_WriteByte(0xA5U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_busy_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), completed);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    BSP_DebugUart_Poll();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 2);
    TEST_ASSERT_EQ_INT(huart1.gState, FAKE_UART_STATE_BUSY_TX);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, 0xA5U);
    BSP_DebugUart_WriteByte(0x5AU);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 2);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, 0xA5U);
    complete_one_debug_byte();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[0], 0xA5U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), completed + 1U);
    BSP_DebugUart_Poll();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 3);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, 0x5AU);
    complete_one_debug_byte();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 2U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[1], 0x5AU);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), completed + 2U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);

    /* 队列满：128 字节排队 + 1 字节正在发送；第 130 个副本只增加 dropped。 */
    completed = BSP_DebugUart_GetCompletedCount();
    fake_uart1_reset_capture();
    BSP_DebugUart_WriteByte(0U); /* active, not counted in queue capacity */
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    for (unsigned i = 1U; i <= BSP_DEBUG_UART_TX_CAPACITY; ++i) {
        BSP_DebugUart_WriteByte((uint8_t)i);
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    BSP_DebugUart_WriteByte(0xEEU);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 1U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), completed);
    for (unsigned i = 0U; i <= BSP_DEBUG_UART_TX_CAPACITY; ++i) {
        complete_one_debug_byte();
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, i + 1U);
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[i], (uint8_t)i);
        if (i < BSP_DEBUG_UART_TX_CAPACITY) { BSP_DebugUart_Poll(); }
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, BSP_DEBUG_UART_TX_CAPACITY + 1U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[BSP_DEBUG_UART_TX_CAPACITY], 128U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(),
                       completed + BSP_DEBUG_UART_TX_CAPACITY + 1U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 1U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);

    /*
     * 目标数据路径：USART2 ISR 只入 RX 环；App_Link_Poll 消费同一字节并镜像；
     * TxCplt 只清忙，下一次 App_Link_Poll 推进队列，USB-TTL 观察到原始值。
     */
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    completed = BSP_DebugUart_GetCompletedCount();
    fake_uart1_reset_capture();
    static const uint8_t bridge_bytes[] = {
        (uint8_t)'A', (uint8_t)'B', 0x00U, 0x0AU, 0x0DU, 0xFFU
    };
    for (unsigned i = 0U; i < sizeof(bridge_bytes); ++i) {
        fake_uart_inject_rx(bridge_bytes[i]);
        BSP_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), completed);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), sizeof(bridge_bytes));
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart1.pTxBuffPtr, bridge_bytes[0]);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 1U); /* unchanged */
    for (unsigned i = 0U; i < sizeof(bridge_bytes); ++i) {
        complete_one_debug_byte();
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, i + 1U);
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[i], bridge_bytes[i]);
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, sizeof(bridge_bytes));
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(),
                       completed + sizeof(bridge_bytes));
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 1U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);

    /*
     * 调试发送错误仅锁存调试通道：USART2 仍能收、App_Link 仍返回成功并计 dropped；
     * 随后 USART2 自身错误仍按原路径返回，不被调试通道吞掉。
     */
    completed = BSP_DebugUart_GetCompletedCount();
    fake_uart1_reset_capture();
    fake_uart1_inject_error(HAL_UART_ERROR_FE);
    BSP_DebugUart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_irq_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    BSP_DebugUart_WriteByte(0x42U);
    BSP_DebugUart_Poll();
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 2U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), completed);
    fake_uart_inject_rx((uint8_t)'Z');
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), sizeof(bridge_bytes) + 1U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 3U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetCompletedCount(), completed);
    fake_uart_inject_error(HAL_UART_ERROR_FE);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), sizeof(bridge_bytes) + 1U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 3U);
    TEST_SUMMARY();
}
