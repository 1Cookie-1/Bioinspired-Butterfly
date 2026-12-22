#include "test_framework.h"
#include "app_config.h"
#include "app_link.h"
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"

static void fresh_case(void)
{
    (void)BSP_Uart_Abort();
    App_Link_OnTransportAbort();
    fake_uart_reset();
}

static void deliver(uint8_t byte)
{
    fake_uart_inject_rx(byte);
    BSP_Uart_IrqHandler();
}

int main(void)
{
    uint32_t base;

    /* 未初始化时主循环收到明确错误，不阻塞、不虚增已处理计数。 */
    fake_uart_reset();
    base = App_Link_GetRxCount();
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base);

    /* 初始化后无数据立即返回；ISR 只入缓冲，计数在进入主循环 Poll 后才增加。 */
    fresh_case();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base);
    for (unsigned i = 0U; i < 5U; ++i) { deliver((uint8_t)('a' + i)); }
    TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, 5);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + 5U);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + 5U);

    /* 单次 Poll 有界：超过预算的积压留到下一轮，不丢字节、不无限占用主循环。 */
    base = App_Link_GetRxCount();
    for (unsigned i = 0U; i < APP_LINK_RX_BUDGET + 8U; ++i) {
        deliver((uint8_t)(i + 1U));
    }
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + APP_LINK_RX_BUDGET);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + APP_LINK_RX_BUDGET + 8U);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + APP_LINK_RX_BUDGET + 8U);

    /* HAL 报告报文错误：主循环先看到错误，不把此前已入队的字节当合法命令处理。 */
    base = App_Link_GetRxCount();
    deliver(0x10U);
    deliver(0x20U);
    fake_uart_inject_error(HAL_UART_ERROR_FE);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&(uint8_t){0}), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);

    /* 接收环形缓冲溢出：锁存 ERR_BUSY，Poll 不消费任何已缓存内容。 */
    fresh_case();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    base = App_Link_GetRxCount();
    for (unsigned i = 0U; i < BSP_UART_RX_CAPACITY + 1U; ++i) {
        deliver((uint8_t)i);
    }
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);

    /* Abort 后可重新初始化，持续接收恢复；累计诊断计数不回退。 */
    fresh_case();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    deliver(0x5AU);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + 1U);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);
    TEST_SUMMARY();
}
