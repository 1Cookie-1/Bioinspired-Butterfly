#include "bsp_jy61_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <string.h>

/*
 * USART3 RX ring: ISR is the sole writer of head/ring/entry epochs and the
 * stream epoch; main is the sole writer of tail. Main resets both indices only
 * after disabling USART3 IRQ. Entry epochs let main discard bytes that predate
 * a loss even if later post-break bytes have already entered the ring.
 */
static uint8_t s_rx_byte;
static volatile uint8_t s_rx_ring[BSP_JY61_UART_RX_RING_SIZE];
static volatile uint32_t s_rx_entry_epoch[BSP_JY61_UART_RX_RING_SIZE];
static volatile uint16_t s_rx_head;
static volatile uint16_t s_rx_tail;
static volatile uint32_t s_rx_epoch;
static volatile bool s_initialized;
static volatile ErrorCode_e s_error;
/*
 * ISR-only handoff from the nested RxCplt path to the ErrorCallback of the
 * same USART3 interrupt. Main only resets it with USART3 IRQ disabled.
 */
static volatile uint32_t s_rx_error_snapshot;
static volatile bool s_rx_error_snapshot_valid;
static BSP_Jy61_UartStats_t s_stats;
#if JY61_DIAG_ENABLE
static BSP_Jy61_UartRuntimeDiag_t s_runtime_diag;
#endif

_Static_assert(BSP_JY61_UART_READ_MAX_STALE_DISCARDS > 0U
               && BSP_JY61_UART_READ_MAX_STALE_DISCARDS
                  <= (BSP_JY61_UART_RX_RING_SIZE - 1U),
               "ReadByte stale budget must be positive and at most ring capacity.");

static uint32_t critical_enter(void)
{
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    return primask;
}

static void critical_exit(uint32_t primask)
{
    __set_PRIMASK(primask);
}

/* Main-loop only. The increment itself is atomic with respect to USART3 ISR. */
static void stats_increment(uint32_t *counter)
{
    uint32_t primask = critical_enter();
    ++*counter;
    critical_exit(primask);
}

static uint16_t next_index(uint16_t index)
{
    uint16_t next = (uint16_t)(index + 1U);
    return next == BSP_JY61_UART_RX_RING_SIZE ? 0U : next;
}

#if JY61_DIAG_ENABLE
static void runtime_diag_reset(void)
{
    s_runtime_diag.config.valid = false;
    s_runtime_diag.first_error.valid = false;
    s_runtime_diag.raw_error_events = 0U;
    s_runtime_diag.raw_ne_events = 0U;
    s_runtime_diag.raw_fe_events = 0U;
    s_runtime_diag.raw_ore_events = 0U;
    s_runtime_diag.raw_pe_events = 0U;
}

static void runtime_diag_capture_config(void)
{
    BSP_Jy61_UartConfigSnapshot_t snapshot;
    uint32_t primask;

    snapshot.valid = true;
    snapshot.pclk1_hz = HAL_RCC_GetPCLK1Freq();
    snapshot.baud_rate = huart3.Init.BaudRate;
    snapshot.word_length = huart3.Init.WordLength;
    snapshot.stop_bits = huart3.Init.StopBits;
    snapshot.parity = huart3.Init.Parity;
    snapshot.mode = huart3.Init.Mode;
    snapshot.hw_flow_ctl = huart3.Init.HwFlowCtl;
    snapshot.over_sampling = huart3.Init.OverSampling;
    snapshot.brr = USART3->BRR;
    snapshot.cr1 = USART3->CR1;
    snapshot.cr2 = USART3->CR2;
    snapshot.cr3 = USART3->CR3;
    snapshot.rcc_cr = RCC->CR;
    snapshot.rcc_cfgr = RCC->CFGR;
    snapshot.gpiob_crh = GPIOB->CRH;
    primask = critical_enter();
    s_runtime_diag.config = snapshot;
    critical_exit(primask);
}
#endif

ErrorCode_e BSP_Jy61_Uart_Init(void)
{
    uint32_t primask;

    if (s_initialized) { return ERR_OK; }
    HAL_NVIC_DisableIRQ(USART3_IRQn);
    HAL_NVIC_ClearPendingIRQ(USART3_IRQn);
    primask = critical_enter();
    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_rx_epoch = 0U;
    s_error = ERR_OK;
    s_rx_error_snapshot = HAL_UART_ERROR_NONE;
    s_rx_error_snapshot_valid = false;
#if JY61_DIAG_ENABLE
    runtime_diag_reset();
#endif
    critical_exit(primask);

    /*
     * CubeMX's generated MX_USART3_UART_Init is void: it handles HAL_UART_Init
     * failure via Error_Handler and returns only after success. Check the HAL
     * postcondition rather than inventing a return value or changing its API.
     */
    MX_USART3_UART_Init();
    if (huart3.gState != HAL_UART_STATE_READY) {
        stats_increment(&s_stats.init_failures);
        primask = critical_enter();
        s_error = ERR_HW_FAULT;
        critical_exit(primask);
        return ERR_HW_FAULT;
    }
    if (HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1U) != HAL_OK) {
        (void)HAL_UART_DeInit(&huart3);
        stats_increment(&s_stats.init_failures);
        primask = critical_enter();
        s_error = ERR_HW_FAULT;
        critical_exit(primask);
        return ERR_HW_FAULT;
    }

#if JY61_DIAG_ENABLE
    /* Non-ISR one-shot sample, published before enabling the USART3 vector. */
    runtime_diag_capture_config();
#endif
    HAL_NVIC_SetPriority(USART3_IRQn, BSP_JY61_UART_IRQ_PREEMPT_PRIORITY,
                         BSP_JY61_UART_IRQ_SUB_PRIORITY);
    primask = critical_enter();
    s_initialized = true;
    critical_exit(primask);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
    return ERR_OK;
}

/* USART3 interrupt context only; no HAL blocking/parsing/float operations. */
void BSP_Jy61_Uart_OnRxComplete(void)
{
    uint16_t next;
    uint32_t snapshot;

    if (!s_initialized) { return; }
    /*
     * HAL sets ErrorCode before invoking UART_Receive_IT on an erroneous RXNE.
     * Capture it before the rearm below reaches UART_Start_Receive_IT, which
     * clears huart3.ErrorCode. A zero value deliberately replaces any old
     * snapshot with "invalid", so a normal completion cannot inherit old bits.
     */
    snapshot = huart3.ErrorCode;
    s_rx_error_snapshot = snapshot;
    s_rx_error_snapshot_valid = snapshot != HAL_UART_ERROR_NONE;
    ++s_stats.rx_received;
    next = next_index(s_rx_head);
    if (next == s_rx_tail) {
        /*
         * Do not overwrite unread bytes. Advance the stream epoch so every
         * previously queued byte becomes explicitly pre-break and is dropped
         * by main. The new byte is the first lost byte of this break.
         */
        ++s_stats.rx_overflow_drops;
        ++s_rx_epoch;
    } else {
        s_rx_entry_epoch[s_rx_head] = s_rx_epoch;
        s_rx_ring[s_rx_head] = s_rx_byte;
        s_rx_head = next;
    }
    if (HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1U) != HAL_OK) {
        ++s_stats.rx_restart_failures;
        ++s_rx_epoch;
        s_error = ERR_HW_FAULT;
        HAL_NVIC_DisableIRQ(USART3_IRQn);
    }
}

/* USART3 interrupt context only. A hardware error is also a stream break. */
void BSP_Jy61_Uart_RecordHalError(BSP_Jy61_UartStats_t *stats,
                                  uint32_t hal_error_code)
{
    if (stats == NULL) { return; }
    ++stats->uart_errors; /* one callback, regardless of how many bits are set */
    if ((hal_error_code & HAL_UART_ERROR_FE) != 0U) { ++stats->fe_errors; }
    if ((hal_error_code & HAL_UART_ERROR_NE) != 0U) { ++stats->ne_errors; }
    if ((hal_error_code & HAL_UART_ERROR_ORE) != 0U) { ++stats->ore_errors; }
    if ((hal_error_code & HAL_UART_ERROR_PE) != 0U) { ++stats->pe_errors; }
}

void BSP_Jy61_Uart_OnError(void)
{
    uint32_t hal_error_code;

    if (!s_initialized) {
        s_rx_error_snapshot = HAL_UART_ERROR_NONE;
        s_rx_error_snapshot_valid = false;
        return;
    }
    /*
     * Prefer the raw bits saved before RxCplt's nested rearm cleared HAL's
     * mutable ErrorCode. Non-RXNE errors never enter OnRxComplete and still use
     * huart3.ErrorCode directly here. Consume the snapshot exactly once.
     */
    if (s_rx_error_snapshot_valid && s_rx_error_snapshot != HAL_UART_ERROR_NONE) {
        hal_error_code = s_rx_error_snapshot;
    } else {
        hal_error_code = huart3.ErrorCode;
    }
    s_rx_error_snapshot = HAL_UART_ERROR_NONE;
    s_rx_error_snapshot_valid = false;
    BSP_Jy61_Uart_RecordHalError(&s_stats, hal_error_code);
    ++s_rx_epoch;
    if (s_error == ERR_OK) { s_error = ERR_HW_FAULT; }
    HAL_NVIC_DisableIRQ(USART3_IRQn);
}

ErrorCode_e BSP_Jy61_Uart_Service(void)
{
    uint32_t primask;

    if (!s_initialized) { return ERR_INVALID_STATE; }
    if (s_error == ERR_OK) { return ERR_OK; }

    stats_increment(&s_stats.recovery_attempts);
    /* All HAL operations are outside critical sections. */
    if (HAL_UART_AbortReceive(&huart3) != HAL_OK) {
        stats_increment(&s_stats.recovery_failures);
        return s_error;
    }
    __HAL_UART_CLEAR_OREFLAG(&huart3);
    if (HAL_UART_Receive_IT(&huart3, &s_rx_byte, 1U) != HAL_OK) {
        stats_increment(&s_stats.recovery_failures);
        primask = critical_enter();
        s_error = ERR_HW_FAULT;
        critical_exit(primask);
        return ERR_HW_FAULT;
    }
    primask = critical_enter();
    s_error = ERR_OK;
    ++s_stats.recoveries;
    critical_exit(primask);
    HAL_NVIC_ClearPendingIRQ(USART3_IRQn);
    HAL_NVIC_EnableIRQ(USART3_IRQn);
    return ERR_OK;
}

void BSP_Jy61_Uart_IrqHandler(void)
{
    if (!s_initialized) { return; }
#if JY61_DIAG_ENABLE
    uint32_t raw_sr;

    /*
     * Read SR once before HAL. SR is read-only and does not clear flags; do
     * not touch DR here. HAL must perform its own original SR/DR sequence.
     */
    raw_sr = USART3->SR;
    if ((raw_sr & (USART_SR_NE | USART_SR_FE | USART_SR_ORE | USART_SR_PE)) != 0U) {
        ++s_runtime_diag.raw_error_events;
        if ((raw_sr & USART_SR_NE) != 0U) { ++s_runtime_diag.raw_ne_events; }
        if ((raw_sr & USART_SR_FE) != 0U) { ++s_runtime_diag.raw_fe_events; }
        if ((raw_sr & USART_SR_ORE) != 0U) { ++s_runtime_diag.raw_ore_events; }
        if ((raw_sr & USART_SR_PE) != 0U) { ++s_runtime_diag.raw_pe_events; }
        if (!s_runtime_diag.first_error.valid) {
            s_runtime_diag.first_error.sr = raw_sr;
            s_runtime_diag.first_error.cr1 = USART3->CR1;
            s_runtime_diag.first_error.cr2 = USART3->CR2;
            s_runtime_diag.first_error.cr3 = USART3->CR3;
            s_runtime_diag.first_error.gpiob_crh = GPIOB->CRH;
            s_runtime_diag.first_error.gpiob_idr = GPIOB->IDR;
            s_runtime_diag.first_error.valid = true;
        }
    }
#else
#endif
    HAL_UART_IRQHandler(&huart3);
}

ErrorCode_e BSP_Jy61_Uart_ReadByte(uint8_t *byte)
{
    uint32_t primask;
    uint32_t stale_discards = 0U;

    if (byte == NULL) { return ERR_INVALID_PARAM; }
    if (!s_initialized) { return ERR_INVALID_STATE; }

    for (;;) {
        primask = critical_enter();
        if (s_error != ERR_OK) {
            ErrorCode_e error = s_error;
            critical_exit(primask);
            return error;
        }
        if (s_rx_tail == s_rx_head) {
            critical_exit(primask);
            return ERR_NOT_FOUND;
        }
        if (s_rx_entry_epoch[s_rx_tail] != s_rx_epoch) {
            /* Never hand a pre-break byte to the parser after a known loss. */
            s_rx_tail = next_index(s_rx_tail);
            ++s_stats.rx_stale_discarded;
            critical_exit(primask);
            ++stale_discards;
            /*
             * Restoring interrupts allows the ISR to create new stale entries.
             * Bound this call itself: after the budget return without inspecting
             * another entry. The next call resumes at the saved tail.
             */
            if (stale_discards >= BSP_JY61_UART_READ_MAX_STALE_DISCARDS) {
                return ERR_NOT_FOUND;
            }
            continue;
        }
        *byte = s_rx_ring[s_rx_tail];
        s_rx_tail = next_index(s_rx_tail);
        critical_exit(primask);
        return ERR_OK;
    }
}

ErrorCode_e BSP_Jy61_Uart_GetError(void)
{
    return s_error;
}

ErrorCode_e BSP_Jy61_Uart_GetStats(BSP_Jy61_UartStats_t *stats)
{
    uint32_t primask;

    if (stats == NULL) { return ERR_INVALID_PARAM; }
    primask = critical_enter();
    *stats = s_stats;
    stats->data_loss_epoch = s_rx_epoch;
    critical_exit(primask);
    return ERR_OK;
}

#if JY61_DIAG_ENABLE
ErrorCode_e BSP_Jy61_Uart_GetRuntimeDiag(BSP_Jy61_UartRuntimeDiag_t *diag)
{
    uint32_t primask;

    if (diag == NULL) { return ERR_INVALID_PARAM; }
    primask = critical_enter();
    *diag = s_runtime_diag;
    critical_exit(primask);
    return ERR_OK;
}
#endif

ErrorCode_e BSP_Jy61_Uart_Abort(void)
{
    ErrorCode_e result = ERR_OK;
    uint32_t primask;

    HAL_NVIC_DisableIRQ(USART3_IRQn);
    if (s_initialized) {
        if (HAL_UART_AbortReceive(&huart3) != HAL_OK) { result = ERR_HW_FAULT; }
        if (HAL_UART_DeInit(&huart3) != HAL_OK) { result = ERR_HW_FAULT; }
    }
    primask = critical_enter();
    s_initialized = false;
    s_error = ERR_OK;
    s_rx_head = 0U;
    s_rx_tail = 0U;
    s_rx_epoch = 0U;
    s_rx_error_snapshot = HAL_UART_ERROR_NONE;
    s_rx_error_snapshot_valid = false;
#if JY61_DIAG_ENABLE
    runtime_diag_reset();
#endif
    memset(&s_stats, 0, sizeof(s_stats));
    critical_exit(primask);
    return result;
}
