/**
 * @file    bsp_uart.c
 * @brief   USART2 中断接收、USART1 调试非阻塞发送及各自错误隔离。
 */
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <stdbool.h>
#include <stddef.h>

#define BSP_UART_IRQ_PREEMPT_PRIORITY 1U
#define BSP_UART_IRQ_SUB_PRIORITY     0U
#define BSP_UART_RX_RING_SIZE         (BSP_UART_RX_CAPACITY + 1U)
#define BSP_DEBUG_UART_IRQ_PREEMPT_PRIORITY 2U
#define BSP_DEBUG_UART_IRQ_SUB_PRIORITY     0U

static uint8_t s_rx_byte;
static volatile uint8_t s_rx_buffer[BSP_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static volatile ErrorCode_e s_error;
static volatile bool s_initialized;

static uint8_t s_debug_tx_buffer[BSP_DEBUG_UART_TX_CAPACITY];
static uint16_t s_debug_tx_head;
static uint16_t s_debug_tx_tail;
static uint16_t s_debug_tx_count;
/* HAL_UART_Transmit_IT 保存该地址到发送完成，字节必须在回调前保持有效。 */
static uint8_t s_debug_tx_byte;
static volatile bool s_debug_tx_busy;
static volatile bool s_debug_initialized;
static volatile ErrorCode_e s_debug_error;
static volatile uint32_t s_debug_tx_completed;
static uint32_t s_debug_tx_dropped;

static bool rx_valid(void)
{
    return s_initialized && s_error == ERR_OK;
}

/* 仅在 USART2 中断上下文调用：保留第一个根因，立即屏蔽该外设 NVIC。 */
static void latch_rx_error(ErrorCode_e error)
{
    if (s_error == ERR_OK) {
        s_error = error;
    }
    HAL_NVIC_DisableIRQ(USART2_IRQn);
}

ErrorCode_e BSP_Uart_Init(void)
{
    if (s_initialized) { return ERR_OK; }

    HAL_NVIC_DisableIRQ(USART2_IRQn);
    HAL_NVIC_ClearPendingIRQ(USART2_IRQn);
    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_error = ERR_OK;

    if (MX_USART2_UART_Init() != HAL_OK) {
        s_error = ERR_HW_FAULT;
        return ERR_HW_FAULT;
    }
    if (HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1U) != HAL_OK) {
        (void)HAL_UART_DeInit(&huart2);
        s_error = ERR_HW_FAULT;
        return ERR_HW_FAULT;
    }

    HAL_NVIC_SetPriority(USART2_IRQn, BSP_UART_IRQ_PREEMPT_PRIORITY,
                         BSP_UART_IRQ_SUB_PRIORITY);
    s_initialized = true;
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    return ERR_OK;
}

ErrorCode_e BSP_Uart_GetError(void)
{
    return s_error;
}

ErrorCode_e BSP_Uart_ReadByte(uint8_t *byte)
{
    uint16_t next;

    if (byte == NULL) { return ERR_INVALID_PARAM; }
    if (!s_initialized) { return ERR_INVALID_STATE; }
    if (s_error != ERR_OK) { return s_error; }
    if (s_rx_tail == s_rx_head) { return ERR_NOT_FOUND; }

    *byte = s_rx_buffer[s_rx_tail];
    next = (uint16_t)(s_rx_tail + 1U);
    if (next == BSP_UART_RX_RING_SIZE) { next = 0U; }
    s_rx_tail = next;
    return ERR_OK;
}

ErrorCode_e BSP_Uart_Abort(void)
{
    HAL_StatusTypeDef status;

    if (!s_initialized) { return ERR_OK; }
    HAL_NVIC_DisableIRQ(USART2_IRQn);
    status = HAL_UART_AbortReceive(&huart2);
    s_initialized = false;
    s_rx_head = 0U;
    s_rx_tail = 0U;
    return (status == HAL_OK) ? ERR_OK : ERR_HW_FAULT;
}

static void debug_tx_start_next(void)
{
    HAL_StatusTypeDef status;
    uint16_t next;

    if (!s_debug_initialized || s_debug_error != ERR_OK || s_debug_tx_busy
        || s_debug_tx_count == 0U) {
        return;
    }

    s_debug_tx_byte = s_debug_tx_buffer[s_debug_tx_tail];
    /*
     * 必须在调用 HAL 前置 busy：HAL 使能 TXE/TC 后，USART1 IRQ 可能在函数
     * 返回前就完成并调用 TxCpltCallback。
     */
    s_debug_tx_busy = true;
    status = HAL_UART_Transmit_IT(&huart1, &s_debug_tx_byte, 1U);
    if (status == HAL_OK) {
        next = (uint16_t)(s_debug_tx_tail + 1U);
        if (next == BSP_DEBUG_UART_TX_CAPACITY) { next = 0U; }
        s_debug_tx_tail = next;
        --s_debug_tx_count;
        return;
    }

    s_debug_tx_busy = false;
    if (status != HAL_BUSY) {
        /* 调试通道失败仅隔离自身；不得触发 USART2 接收故障或舵机停机。 */
        if (s_debug_error == ERR_OK) { s_debug_error = ERR_HW_FAULT; }
        HAL_NVIC_DisableIRQ(USART1_IRQn);
    }
    /* HAL_BUSY：队首字节未出队，下一轮 Poll 重试，不覆盖其他发送者。 */
}

ErrorCode_e BSP_DebugUart_Init(void)
{
    if (s_debug_initialized) { return ERR_OK; }

    HAL_NVIC_DisableIRQ(USART1_IRQn);
    HAL_NVIC_ClearPendingIRQ(USART1_IRQn);
    s_debug_tx_head = 0U;
    s_debug_tx_tail = 0U;
    s_debug_tx_count = 0U;
    s_debug_tx_busy = false;
    s_debug_error = ERR_OK;
    s_debug_tx_completed = 0U;
    s_debug_tx_dropped = 0U;

    if (MX_USART1_UART_Init() != HAL_OK) {
        s_debug_error = ERR_HW_FAULT;
        return ERR_HW_FAULT;
    }

    HAL_NVIC_SetPriority(USART1_IRQn, BSP_DEBUG_UART_IRQ_PREEMPT_PRIORITY,
                         BSP_DEBUG_UART_IRQ_SUB_PRIORITY);
    s_debug_initialized = true;
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    return ERR_OK;
}

void BSP_DebugUart_WriteByte(uint8_t byte)
{
    uint16_t next;

    if (!s_debug_initialized || s_debug_error != ERR_OK
        || s_debug_tx_count >= BSP_DEBUG_UART_TX_CAPACITY) {
        ++s_debug_tx_dropped;
        return;
    }

    s_debug_tx_buffer[s_debug_tx_head] = byte;
    next = (uint16_t)(s_debug_tx_head + 1U);
    if (next == BSP_DEBUG_UART_TX_CAPACITY) { next = 0U; }
    s_debug_tx_head = next;
    ++s_debug_tx_count;
    debug_tx_start_next();
}

void BSP_DebugUart_Poll(void)
{
    debug_tx_start_next();
}

ErrorCode_e BSP_DebugUart_GetError(void)
{
    return s_debug_error;
}

uint32_t BSP_DebugUart_GetCompletedCount(void)
{
    return s_debug_tx_completed;
}

uint32_t BSP_DebugUart_GetDroppedCount(void)
{
    return s_debug_tx_dropped;
}

void BSP_DebugUart_IrqHandler(void)
{
    if (!s_debug_initialized) { return; }
    HAL_UART_IRQHandler(&huart1);
}

void BSP_Uart_IrqHandler(void)
{
    if (!s_initialized) { return; }
    HAL_UART_IRQHandler(&huart2);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    uint16_t next;

    if (huart != &huart2 || !rx_valid()) { return; }
    next = (uint16_t)(s_rx_head + 1U);
    if (next == BSP_UART_RX_RING_SIZE) { next = 0U; }
    if (next == s_rx_tail) {
        /* 不覆盖主循环尚未取走的字节；丢弃本次新字节并进入故障边界。 */
        latch_rx_error(ERR_BUSY);
        return;
    }

    s_rx_buffer[s_rx_head] = s_rx_byte;
    s_rx_head = next;
    if (HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1U) != HAL_OK) {
        latch_rx_error(ERR_HW_FAULT);
    }
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart2) {
        latch_rx_error(ERR_HW_FAULT);
    } else if (huart == &huart1 && s_debug_initialized) {
        if (s_debug_error == ERR_OK) { s_debug_error = ERR_HW_FAULT; }
        HAL_NVIC_DisableIRQ(USART1_IRQn);
    }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart != &huart1 || !s_debug_initialized) { return; }
    s_debug_tx_busy = false;
    ++s_debug_tx_completed;
}
