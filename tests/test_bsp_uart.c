#include "test_framework.h"
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"

static void fresh_case(void)
{
    (void)BSP_Uart_Abort();
    fake_uart_reset();
}

int main(void)
{
    uint8_t byte = 0U;

    /* 未初始化：不访问 HAL、不取数据；错误查询和 Abort 可安全调用。 */
    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(NULL), ERR_INVALID_PARAM);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_uart_irq_calls, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_uart_abort_calls, 0);

    /*
     * CubeMX MX wrapper is void. Fake HAL init reports HAL_ERROR and leaves
     * gState non-READY; BSP's postcondition check rejects startup without
     * arming receive or enabling IRQ.
     */
    fresh_case();
    fake_uart_init_result = HAL_ERROR;
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_uart_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_hal_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 0);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enable_calls, 0);
    TEST_ASSERT_EQ_INT(fake_uart_deinit_calls, 0);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);

    /* UART 本身初始化成功但 HAL_UART_Receive_IT 失败：清理外设并报告错误。 */
    fresh_case();
    fake_uart_receive_fail_remaining = 1;
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_uart_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_deinit_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enable_calls, 0);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);

    /* 成功初始化：挂接一字节接收后才使能 NVIC；重复初始化幂等。 */
    fresh_case();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_uart_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_hal_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enable_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_uart_last_preempt_priority, 1U);
    TEST_ASSERT_EQ_INT(fake_uart_last_sub_priority, 0U);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_clear_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_irq_calls, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_uart_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enable_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_NOT_FOUND);

    /* ISR 每次只收一字节并由 RxCplt 回调重新挂接；主循环取到原始字节。 */
    fake_uart_inject_rx(0xA5U);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_uart_irq_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 2);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_OK);
    TEST_ASSERT_EQ_INT(byte, 0xA5U);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_NOT_FOUND);

    /* 任意 8 位值都是传输层合法载荷；中断期间主循环计数/取走动作尚未发生。 */
    static const uint8_t opaque_bytes[] = {0x00U, 0xFFU, 0x7FU, 0x80U};
    for (unsigned i = 0U; i < sizeof(opaque_bytes); ++i) {
        fake_uart_inject_rx(opaque_bytes[i]);
        BSP_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, 5);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 6);
    for (unsigned i = 0U; i < sizeof(opaque_bytes); ++i) {
        TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_OK);
        TEST_ASSERT_EQ_INT(byte, opaque_bytes[i]);
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_NOT_FOUND);

    /* Abort 禁用 NVIC、停止 HAL 接收并丢弃缓冲；随后可重新初始化。 */
    fake_uart_inject_rx(0x31U);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_uart_abort_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_uart_irq_calls, 6); /* stale vector cannot reach HAL */

    /* 精确填满 64 字节：每字节都重新挂接且主循环按序取得。 */
    fresh_case();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    for (unsigned i = 0U; i < BSP_UART_RX_CAPACITY; ++i) {
        fake_uart_inject_rx((uint8_t)i);
        BSP_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, (int)BSP_UART_RX_CAPACITY);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, (int)BSP_UART_RX_CAPACITY + 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    for (unsigned i = 0U; i < BSP_UART_RX_CAPACITY; ++i) {
        TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_OK);
        TEST_ASSERT_EQ_INT(byte, (uint8_t)i);
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_NOT_FOUND);

    /* 再满一次后第 65 字节不覆盖旧数据：锁存 ERR_BUSY、NVIC 关闭、不再重挂。 */
    for (unsigned i = 0U; i < BSP_UART_RX_CAPACITY; ++i) {
        fake_uart_inject_rx((uint8_t)(0x80U + i));
        BSP_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    fake_uart_inject_rx(0x5AU);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, 129);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 129); /* overflow byte not rearmed */
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 0);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_BUSY);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_BUSY); /* abort preserves latched cause */

    /* 各 UART 硬件错误均在回调锁存为致命错误、关闭 NVIC 并阻止继续读取。 */
    static const uint32_t uart_errors[] = {
        HAL_UART_ERROR_PE, HAL_UART_ERROR_NE, HAL_UART_ERROR_FE, HAL_UART_ERROR_ORE
    };
    for (unsigned i = 0U; i < sizeof(uart_errors) / sizeof(uart_errors[0]); ++i) {
        fresh_case();
        TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
        fake_uart_inject_rx(0x55U);
        fake_uart_inject_error(uart_errors[i]);
        BSP_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(fake_uart_error_callback_calls, 1);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
        TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_HW_FAULT);
        TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
        TEST_ASSERT_EQ_INT(fake_uart_abort_calls, 1);
    }

    /* 接收回调中重新挂接失败：锁存错误，不能继续以已失效的接收链运行。 */
    fresh_case();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    fake_uart_receive_fail_remaining = 1;
    fake_uart_inject_rx(0x66U);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_it_calls, 2);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 0);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_HW_FAULT);

    /* Abort 的底层失败也向上报告，同时保证本地 NVIC 已屏蔽、状态不可再用。 */
    fresh_case();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    fake_uart_abort_result = HAL_ERROR;
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&byte), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_SUMMARY();
}
