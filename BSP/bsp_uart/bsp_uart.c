/**
 * @file    bsp_uart.c
 * @brief   USART2 中断双向收发、USART1 调试非阻塞发送及各自错误隔离。
 */
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <stdbool.h>
#include <stddef.h>

#define BSP_UART_IRQ_PREEMPT_PRIORITY       1U
#define BSP_UART_IRQ_SUB_PRIORITY           0U
#define BSP_UART_RX_RING_SIZE               (BSP_UART_RX_CAPACITY + 1U)
#define BSP_DEBUG_UART_IRQ_PREEMPT_PRIORITY 2U
#define BSP_DEBUG_UART_IRQ_SUB_PRIORITY     0U

/*
 * 两个 UART 各用一个单字节 HAL IT 引擎。发送环只由主循环访问；ISR 只通过
 * busy/completed/error 与主循环交接。active_byte 的地址交给 HAL，必须保持静态
 * 生命周期直到 TxCpltCallback。
 */
typedef struct {
    uint8_t *buffer;
    uint16_t capacity;
    uint16_t head;
    uint16_t tail;
    uint16_t count;
    uint8_t active_byte;
    UART_HandleTypeDef *huart;
    IRQn_Type irq;
    volatile bool initialized;
    volatile bool busy;
    volatile ErrorCode_e error;
    volatile uint32_t completed;
    uint32_t dropped;
} Bsp_UartTx_t;

static uint8_t s_rx_byte;
static volatile uint8_t s_rx_buffer[BSP_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static volatile ErrorCode_e s_error;
static volatile bool s_initialized;

static uint8_t s_tx_buffer[BSP_UART_TX_CAPACITY];
static uint8_t s_debug_tx_buffer[BSP_DEBUG_UART_TX_CAPACITY];
static Bsp_UartTx_t s_uart_tx;
static Bsp_UartTx_t s_debug_tx;

static bool rx_valid(void)
{
    return s_initialized && s_error == ERR_OK;
}

static void tx_reset(Bsp_UartTx_t *tx, uint8_t *buffer, uint16_t capacity,
                     UART_HandleTypeDef *huart, IRQn_Type irq)
{
    tx->buffer = buffer;
    tx->capacity = capacity;
    tx->head = 0U;
    tx->tail = 0U;
    tx->count = 0U;
    tx->active_byte = 0U;
    tx->huart = huart;
    tx->irq = irq;
    tx->initialized = false;
    tx->busy = false;
    tx->error = ERR_OK;
    tx->completed = 0U;
    tx->dropped = 0U;
}

static void tx_latch_error(Bsp_UartTx_t *tx, ErrorCode_e error)
{
    if (tx->error == ERR_OK) { tx->error = error; }
    HAL_NVIC_DisableIRQ(tx->irq);
}

static void tx_start_next(Bsp_UartTx_t *tx)
{
    HAL_StatusTypeDef status;
    uint16_t next;

    if (!tx->initialized || tx->error != ERR_OK || tx->busy || tx->count == 0U) {
        return;
    }

    tx->active_byte = tx->buffer[tx->tail];
    /*
     * 必须在调用 HAL 前置 busy：HAL 使能 TXE/TC 后，UART IRQ 可能在函数返回前
     * 就完成并调用 TxCpltCallback。
     */
    tx->busy = true;
    status = HAL_UART_Transmit_IT(tx->huart, &tx->active_byte, 1U);
    if (status == HAL_OK) {
        next = (uint16_t)(tx->tail + 1U);
        if (next == tx->capacity) { next = 0U; }
        tx->tail = next;
        --tx->count;
        return;
    }

    tx->busy = false;
    if (status != HAL_BUSY) {
        /* HAL_BUSY：队首未出队，下一轮 Poll 重试，不覆盖其他发送者的数据。 */
        tx_latch_error(tx, ERR_HW_FAULT);
    }
}

static ErrorCode_e tx_enqueue(Bsp_UartTx_t *tx, uint8_t byte)
{
    uint16_t next;

    if (!tx->initialized) {
        ++tx->dropped;
        return ERR_INVALID_STATE;
    }
    if (tx->error != ERR_OK) {
        ++tx->dropped;
        return tx->error;
    }
    if (tx->count >= tx->capacity) {
        ++tx->dropped;
        return ERR_BUSY;
    }

    tx->buffer[tx->head] = byte;
    next = (uint16_t)(tx->head + 1U);
    if (next == tx->capacity) { next = 0U; }
    tx->head = next;
    ++tx->count;
    tx_start_next(tx);
    return ERR_OK;
}

static void tx_complete(Bsp_UartTx_t *tx)
{
    if (!tx->initialized) { return; }
    tx->busy = false;
    ++tx->completed;
}

/* 仅在 USART2 中断上下文调用：保留第一个根因，立即屏蔽该外设 NVIC。 */
static void latch_rx_error(ErrorCode_e error)
{
    if (s_error == ERR_OK) { s_error = error; }
    if (s_uart_tx.error == ERR_OK) { s_uart_tx.error = error; }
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
    tx_reset(&s_uart_tx, s_tx_buffer, BSP_UART_TX_CAPACITY, &huart2, USART2_IRQn);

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
    s_uart_tx.initialized = true;
    s_initialized = true;
    HAL_NVIC_EnableIRQ(USART2_IRQn);
    return ERR_OK;
}

ErrorCode_e BSP_Uart_GetError(void)
{
    return (s_error != ERR_OK) ? s_error : s_uart_tx.error;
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

ErrorCode_e BSP_Uart_WriteByte(uint8_t byte)
{
    ErrorCode_e result;

    if (!s_initialized) {
        ++s_uart_tx.dropped;
        return ERR_INVALID_STATE;
    }
    if (s_error != ERR_OK) {
        ++s_uart_tx.dropped;
        return s_error;
    }

    result = tx_enqueue(&s_uart_tx, byte);
    if (result == ERR_OK && s_uart_tx.error != ERR_OK) {
        result = s_uart_tx.error;
    }
    if (result == ERR_BUSY || result == ERR_HW_FAULT) {
        /*
         * Echo 是生产链路，不做调试通道那样的静默丢弃：队列满/发送失败
         * 锁存到既有 UART 错误，由 App_Link 返回给 App 故障边界。
         */
        if (s_error == ERR_OK) { s_error = result; }
        if (s_uart_tx.error == ERR_OK) { s_uart_tx.error = result; }
        HAL_NVIC_DisableIRQ(USART2_IRQn);
    }
    return result;
}

void BSP_Uart_TxPoll(void)
{
    if (!s_initialized) { return; }
    if (s_error != ERR_OK) {
        if (s_uart_tx.error == ERR_OK) { s_uart_tx.error = s_error; }
        return;
    }
    tx_start_next(&s_uart_tx);
}

uint32_t BSP_Uart_GetTxCompletedCount(void)
{
    return s_uart_tx.completed;
}

uint32_t BSP_Uart_GetTxDroppedCount(void)
{
    return s_uart_tx.dropped;
}

ErrorCode_e BSP_Uart_Abort(void)
{
    HAL_StatusTypeDef rx_status;
    HAL_StatusTypeDef tx_status;

    if (!s_initialized) { return ERR_OK; }
    HAL_NVIC_DisableIRQ(USART2_IRQn);
    rx_status = HAL_UART_AbortReceive(&huart2);
    tx_status = HAL_UART_AbortTransmit(&huart2);
    s_initialized = false;
    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_uart_tx.initialized = false;
    s_uart_tx.busy = false;
    s_uart_tx.head = 0U;
    s_uart_tx.tail = 0U;
    s_uart_tx.count = 0U;
    return (rx_status == HAL_OK && tx_status == HAL_OK) ? ERR_OK : ERR_HW_FAULT;
}

ErrorCode_e BSP_DebugUart_Init(void)
{
    if (s_debug_tx.initialized) { return ERR_OK; }

    HAL_NVIC_DisableIRQ(USART1_IRQn);
    HAL_NVIC_ClearPendingIRQ(USART1_IRQn);
    tx_reset(&s_debug_tx, s_debug_tx_buffer, BSP_DEBUG_UART_TX_CAPACITY,
             &huart1, USART1_IRQn);

    if (MX_USART1_UART_Init() != HAL_OK) {
        s_debug_tx.error = ERR_HW_FAULT;
        return ERR_HW_FAULT;
    }

    HAL_NVIC_SetPriority(USART1_IRQn, BSP_DEBUG_UART_IRQ_PREEMPT_PRIORITY,
                         BSP_DEBUG_UART_IRQ_SUB_PRIORITY);
    s_debug_tx.initialized = true;
    HAL_NVIC_EnableIRQ(USART1_IRQn);
    return ERR_OK;
}

void BSP_DebugUart_WriteByte(uint8_t byte)
{
    /* 调试副本是旁路观察：满/错误只由本通道累计 dropped，永不回传故障。 */
    (void)tx_enqueue(&s_debug_tx, byte);
}

void BSP_DebugUart_Poll(void)
{
    tx_start_next(&s_debug_tx);
}

ErrorCode_e BSP_DebugUart_GetError(void)
{
    return s_debug_tx.error;
}

uint32_t BSP_DebugUart_GetCompletedCount(void)
{
    return s_debug_tx.completed;
}

uint32_t BSP_DebugUart_GetDroppedCount(void)
{
    return s_debug_tx.dropped;
}

void BSP_DebugUart_IrqHandler(void)
{
    if (!s_debug_tx.initialized) { return; }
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
    } else if (huart == &huart1 && s_debug_tx.initialized) {
        tx_latch_error(&s_debug_tx, ERR_HW_FAULT);
    }
}

void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart == &huart1) {
        tx_complete(&s_debug_tx);
    } else if (huart == &huart2) {
        tx_complete(&s_uart_tx);
    }
}
