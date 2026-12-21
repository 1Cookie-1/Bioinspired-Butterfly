#include "test_framework.h"
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"

int main(void)
{
    static const uint8_t hello[] = {'h', 'e', 'l', 'l', 'o'};
    static const uint8_t fifo_bytes[] = {
        0x00U, 0x7FU, 0x80U, 0xFFU, (uint8_t)'A', (uint8_t)'\r', (uint8_t)'\n', 0x5AU
    };
    uint32_t completed;

    /* 先按现有两路初始化：USART2 RX/TX 与 USART1 调试镜像共存。 */
    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_READY);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);

    /*
     * USART2 非阻塞发送 FIFO：首字节直接进入 HAL IT，其余排队。
     * 继续写入不能覆盖正在发送的静态暂存；每次 TC 后 Poll 启动下一字节。
     */
    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(fifo_bytes[0]), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_BUSY_TX);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, fifo_bytes[0]);
    for (unsigned i = 1U; i < sizeof(fifo_bytes); ++i) {
        TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(fifo_bytes[i]), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, fifo_bytes[0]);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);

    for (unsigned i = 0U; i < sizeof(fifo_bytes); ++i) {
        BSP_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, i + 1U);
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[i], fifo_bytes[i]);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), i + 1U);
        if (i + 1U < sizeof(fifo_bytes)) {
            BSP_Uart_TxPoll();
            TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, i + 2U);
            TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, fifo_bytes[i + 1U]);
        }
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), sizeof(fifo_bytes));
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_READY);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);

    /*
     * HAL_BUSY：字节仍留在队列，不计 dropped、不锁存错误；下一次 Poll 重试。
     * 成功后发送 A5 期间再入队 5A，A5 的静态暂存内容/地址含义保持不变。
     */
    completed = BSP_Uart_GetTxCompletedCount();
    fake_uart2_reset_capture();
    fake_usart2_force_busy_remaining = 1;
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(0xA5U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_busy_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 2);
    TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_BUSY_TX);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, 0xA5U);
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(0x5AU), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 2);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, 0xA5U);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[0], 0xA5U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed + 1U);
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 3);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, 0x5AU);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 2U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[1], 0x5AU);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed + 2U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);

    /*
     * Echo 发送引擎仍可非阻塞回发 hello；App 层是否调用由协议响应策略决定。
     * 保留该传输层回归，同时由 test_app_protocol 验证业务响应已升级为文本。
     */
    completed = BSP_Uart_GetTxCompletedCount();
    fake_uart2_reset_capture();
    for (unsigned i = 0U; i < sizeof(hello); ++i) {
        TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(hello[i]), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, hello[0]);
    for (unsigned i = 0U; i < sizeof(hello); ++i) {
        BSP_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, i + 1U);
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[i], hello[i]);
        BSP_Uart_TxPoll();
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed + sizeof(hello));
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);

    /*
     * Echo 队列满：1 个活动字节 + 128 个排队字节后的新字节返回 ERR_BUSY，
     * 只增加 Echo dropped，锁存生产 UART 错误并禁用 USART2 IRQ；活动数据不变。
     */
    completed = BSP_Uart_GetTxCompletedCount();
    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(0U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    for (unsigned i = 1U; i <= BSP_UART_TX_CAPACITY; ++i) {
        TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)i), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(0xEEU), ERR_BUSY);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 1U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_uart_abort_tx_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0U);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);

    /*
     * HAL_UART_Transmit_IT 启动时返回 HAL_ERROR：只锁存 UART 故障/禁用 NVIC，
     * 本次 Write 返回 ERR_HW_FAULT；Abort/重新 Init 可清理并恢复 RX/TX。
     */
    fake_uart2_reset_capture();
    fake_usart2_force_error_remaining = 1;
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(0x99U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);

    /*
     * USART2 接收侧故障与 Echo 发送并发：错误进入原 BSP_Uart 故障路径并
     * 锁存到发送，活动字节不被覆盖、不再接受回发；USART1 调试通道保持独立。
     */
    completed = BSP_Uart_GetTxCompletedCount();
    fake_uart2_reset_capture();
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)'!'), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(*huart2.pTxBuffPtr, (uint8_t)'!');
    fake_uart_inject_error(HAL_UART_ERROR_FE);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxCompletedCount(), completed);
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte(0x42U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxDroppedCount(), 1U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_SUMMARY();
}
