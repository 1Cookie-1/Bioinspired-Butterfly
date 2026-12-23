#include "bsp_jy61_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <string.h>

static uint8_t s_rx_byte;
static uint8_t s_rx_ring[BSP_JY61_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static bool s_initialized;
static volatile ErrorCode_e s_error;
static BSP_Jy61_UartStats_t s_stats;

static uint16_t next_index(uint16_t index)
{
    uint16_t next = (uint16_t)(index + 1U);
    return next == BSP_JY61_UART_RX_RING_SIZE ? 0U : next;
}

ErrorCode_e BSP_Jy61_Uart_Init(void)
{
    if (s_initialized) { return ERR_OK; }
    HAL_NVIC_DisableIRQ(USART3_IRQn);
    HAL_NVIC_ClearPendingIRQ(USART3_IRQn);
    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_error = ERR_OK;
    if (s_stats.uart_errors == 0U && s_stats.init_failures == 0U
        && s_stats.rx_received == 0U && s_stats.recoveries == 0U) {
        memset(&s_stats, 0, sizeof(s_stats));
    }

    if (MX_USART3_UART_Init() != HAL_OK) {
        ++s_stats.init_failures;
        s_error = ERR_HW_FAULT;
        return s_error;
    }
    if (HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1U) != HAL_OK) {
        (void)HAL_UART_DeInit(&huart3);
        ++s_stats.init_failures;
        s_error = ERR_HW_FAULT;
        return s_error;
    }

    HAL_NVIC_SetPriority(USART3_IRQn, BSP_JY61_UART_IRQ_PREEMPT_PRIORITY,
                         BSP_JY61_UART_IRQ_SUB_PRIORITY);
    s_initialized = true;
    HAL_NVIC_EnableIRQ(USART3_IRQn);
    return ERR_OK;
}

void BSP_Jy61_Uart_OnRxComplete(void)
{
    uint16_t next;

    if (!s_initialized) { return; }
    ++s_stats.rx_received;
    next = next_index(s_rx_head);
    if (next == s_rx_tail) {
        /* Preserve unread bytes. A corrupted partial frame is rejected by parser. */
        ++s_stats.rx_overflow_drops;
    } else {
        s_rx_ring[s_rx_head] = s_rx_byte;
        s_rx_head = next;
    }
    if (HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1U) != HAL_OK) {
        ++s_stats.rx_restart_failures;
        s_error = ERR_HW_FAULT;
        HAL_NVIC_DisableIRQ(USART3_IRQn);
    }
}

void BSP_Jy61_Uart_OnError(void)
{
    if (!s_initialized) { return; }
    ++s_stats.uart_errors;
    if (s_error == ERR_OK) { s_error = ERR_HW_FAULT; }
    HAL_NVIC_DisableIRQ(USART3_IRQn);
}

ErrorCode_e BSP_Jy61_Uart_Service(void)
{
    if (!s_initialized) { return ERR_INVALID_STATE; }
    if (s_error == ERR_OK) { return ERR_OK; }

    ++s_stats.recovery_attempts;
    if (HAL_UART_AbortReceive(&huart3) != HAL_OK) {
        ++s_stats.recovery_failures;
        return s_error;
    }
    __HAL_UART_CLEAR_OREFLAG(&huart3);
    if (HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1U) != HAL_OK) {
        ++s_stats.recovery_failures;
        s_error = ERR_HW_FAULT;
        return s_error;
    }
    HAL_NVIC_ClearPendingIRQ(USART3_IRQn);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
    s_error = ERR_OK;
    ++s_stats.recoveries;
    return ERR_OK;
}

void BSP_Jy61_Uart_IrqHandler(void)
{
    if (!s_initialized) { return; }
    HAL_UART_IRQHandler(&huart3);
}

ErrorCode_e BSP_Jy61_Uart_ReadByte(uint8_t *byte)
{
    if (byte == NULL) { return ERR_INVALID_PARAM; }
    if (!s_initialized) { return ERR_INVALID_STATE; }
    if (s_error != ERR_OK) { return s_error; }
    if (s_rx_tail == s_rx_head) { return ERR_NOT_FOUND; }

    *byte = s_rx_ring[s_rx_tail];
    s_rx_tail = next_index(s_rx_tail);
    return ERR_OK;
}

ErrorCode_e BSP_Jy61_Uart_GetError(void)
{
    return s_error;
}

ErrorCode_e BSP_Jy61_Uart_GetStats(BSP_Jy61_UartStats_t *stats)
{
    if (stats == NULL) { return ERR_INVALID_PARAM; }
    *stats = s_stats;
    return ERR_OK;
}

ErrorCode_e BSP_Jy61_Uart_Abort(void)
{
    ErrorCode_e result = ERR_OK;

    HAL_NVIC_DisableIRQ(USART3_IRQn);
    if (s_initialized) {
        if (HAL_UART_AbortReceive(&huart3) != HAL_OK) { result = ERR_HW_FAULT; }
        if (HAL_UART_DeInit(&huart3) != HAL_OK) { result = ERR_HW_FAULT; }
    }
    s_initialized = false;
    s_error = ERR_OK;
    s_rx_head = 0U;
    s_rx_tail = 0U;
    memset(&s_stats, 0, sizeof(s_stats));
    return result;
}
