/** Main-loop Bluetooth byte consumer; never runs in ISR context. */
#include "app_link.h"
#include "app_config.h"
#include "bsp_uart.h"

static uint32_t s_rx_count;

ErrorCode_e App_Link_Poll(void)
{
    uint8_t byte;
    ErrorCode_e result;

    result = BSP_Uart_GetError();
    if (result != ERR_OK) { return result; }

    for (uint32_t i = 0U; i < APP_LINK_RX_BUDGET; ++i) {
        result = BSP_Uart_ReadByte(&byte);
        if (result == ERR_NOT_FOUND) { return ERR_OK; }
        if (result != ERR_OK) { return result; }
        ++s_rx_count;
    }
    return ERR_OK;
}

uint32_t App_Link_GetRxCount(void)
{
    return s_rx_count;
}
