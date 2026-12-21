/** Main-loop Bluetooth byte consumer, non-blocking Echo and USB-TTL mirror. */
#include "app_link.h"
#include "app_config.h"
#include "bsp_uart.h"

static uint32_t s_rx_count;

ErrorCode_e App_Link_Poll(void)
{
    uint8_t byte;
    ErrorCode_e result;

    /* 发送完成中断只唤醒主循环；这里继续推进上一轮留下的两个发送队列。 */
    BSP_Uart_TxPoll();
    BSP_DebugUart_Poll();
    result = BSP_Uart_GetError();
    if (result != ERR_OK) { return result; }

    for (uint32_t i = 0U; i < APP_LINK_RX_BUDGET; ++i) {
        result = BSP_Uart_ReadByte(&byte);
        if (result == ERR_NOT_FOUND) { return ERR_OK; }
        if (result != ERR_OK) { return result; }
        ++s_rx_count;
        /* 调试副本是旁路观察：满/发送错误由调试 BSP 自行计数，不影响返回值。 */
        BSP_DebugUart_WriteByte(byte);
        /* Echo 是生产链路：队列满或发送错误返回给 App 故障边界，不静默丢字节。 */
        result = BSP_Uart_WriteByte(byte);
        if (result != ERR_OK) { return result; }
    }
    return ERR_OK;
}

uint32_t App_Link_GetRxCount(void)
{
    return s_rx_count;
}
