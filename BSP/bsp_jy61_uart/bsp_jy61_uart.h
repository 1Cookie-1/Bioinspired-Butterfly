/**
 * @file    bsp_jy61_uart.h
 * @brief   Dedicated USART3 receive transport for JY61P.
 *          ISR only stores bytes; all parsing and recovery orchestration run in main.
 */
#ifndef BSP_JY61_UART_H
#define BSP_JY61_UART_H

#include "common_types.h"
#include "error_code.h"
#include "jy61_diag_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BSP_JY61_UART_RX_RING_SIZE 128U
#define BSP_JY61_UART_READ_MAX_STALE_DISCARDS (BSP_JY61_UART_RX_RING_SIZE - 1U)
#define BSP_JY61_UART_IRQ_PREEMPT_PRIORITY 3U
#define BSP_JY61_UART_IRQ_SUB_PRIORITY 0U

typedef struct {
    uint32_t rx_received;          /* bytes delivered by HAL RX-complete */
    uint32_t rx_overflow_drops;    /* bytes discarded because the static ring was full */
    /**
     * Monotonic data-loss epoch since Init/Abort. Incremented in ISR context
     * when queued bytes are dropped, the receiver reports an error, or rearm
     * fails. A changed epoch is the explicit stream-break notification.
     */
    uint32_t data_loss_epoch;
    uint32_t rx_stale_discarded;   /* tagged pre-break bytes discarded by main */
    uint32_t rx_restart_failures;  /* one-byte rearm failures observed in ISR */
    uint32_t uart_errors;          /* HAL error callbacks for USART3 */
    uint32_t fe_errors;            /* callbacks with HAL_UART_ERROR_FE set */
    uint32_t ne_errors;            /* callbacks with HAL_UART_ERROR_NE set */
    uint32_t ore_errors;           /* callbacks with HAL_UART_ERROR_ORE set */
    uint32_t pe_errors;            /* callbacks with HAL_UART_ERROR_PE set */
    uint32_t recovery_attempts;
    uint32_t recovery_failures;
    uint32_t recoveries;
    uint32_t init_failures;
} BSP_Jy61_UartStats_t;

#if JY61_DIAG_ENABLE
/** One non-ISR sample taken after successful USART3 initialization. */
typedef struct {
    bool valid;
    uint32_t pclk1_hz;
    uint32_t baud_rate;
    uint32_t word_length;
    uint32_t stop_bits;
    uint32_t parity;
    uint32_t mode;
    uint32_t hw_flow_ctl;
    uint32_t over_sampling;
    uint32_t brr;
    uint32_t cr1;
    uint32_t cr2;
    uint32_t cr3;
    uint32_t rcc_cr;
    uint32_t rcc_cfgr;
    uint32_t gpiob_crh;
} BSP_Jy61_UartConfigSnapshot_t;

/** Read-only register values captured before the first erroneous HAL IRQ. */
typedef struct {
    bool valid;
    uint32_t sr;
    uint32_t cr1;
    uint32_t cr2;
    uint32_t cr3;
    uint32_t gpiob_crh;
    uint32_t gpiob_idr;
} BSP_Jy61_UartFirstErrorSnapshot_t;

/**
 * Runtime register evidence. Raw counters count USART3 IRQ entries whose
 * pre-HAL SR had an error flag; they are independent of the HAL callback
 * stats. Every uint32 raw counter wraps modulo 2^32.
 */
typedef struct {
    BSP_Jy61_UartConfigSnapshot_t config;
    BSP_Jy61_UartFirstErrorSnapshot_t first_error;
    uint32_t raw_error_events;
    uint32_t raw_ne_events;
    uint32_t raw_fe_events;
    uint32_t raw_ore_events;
    uint32_t raw_pe_events;
} BSP_Jy61_UartRuntimeDiag_t;
#endif

/**
 * Account one HAL_UART_ErrorCallback for huart3. The total increments once;
 * each set FE/NE/ORE/PE bit increments its own counter independently. All
 * counters use defined uint32 modulo-2^32 wrap. Pure helper, no HAL calls:
 * ISR calls it directly under its exclusive execution context; test code may
 * supply a local stats object. NULL stats is ignored.
 */
void BSP_Jy61_Uart_RecordHalError(BSP_Jy61_UartStats_t *stats,
                                  uint32_t hal_error_code);

/** Initialize USART3 exactly once; repeated calls on a live instance are harmless. */
ErrorCode_e BSP_Jy61_Uart_Init(void);

/**
 * Main-loop service. If an RX error interrupted the HAL receive, abort the old
 * receive state, clear stale flags and rearm one byte. Does not touch UART1/2.
 */
ErrorCode_e BSP_Jy61_Uart_Service(void);

/** USART3 vector target. */
void BSP_Jy61_Uart_IrqHandler(void);

/**
 * Nonblocking pop in FIFO order: ERR_OK with one live-epoch byte, ERR_NOT_FOUND
 * when empty or when the per-call stale-discard budget is reached, or error.
 * One call discards at most BSP_JY61_UART_READ_MAX_STALE_DISCARDS old-epoch
 * bytes. The budget is exhausted by returning; the next call resumes cleanup.
 */
ErrorCode_e BSP_Jy61_Uart_ReadByte(uint8_t *byte);
ErrorCode_e BSP_Jy61_Uart_GetError(void);

/**
 * Copy a coherent multi-field diagnostics snapshot with a short IRQ-masked
 * critical section. No HAL calls or blocking work occur inside the section.
 */
ErrorCode_e BSP_Jy61_Uart_GetStats(BSP_Jy61_UartStats_t *stats);

#if JY61_DIAG_ENABLE
/**
 * Copy a coherent runtime register evidence snapshot under a short PRIMASK
 * critical section. NULL returns ERR_INVALID_PARAM. No register or HAL access
 * occurs in this getter.
 */
ErrorCode_e BSP_Jy61_Uart_GetRuntimeDiag(BSP_Jy61_UartRuntimeDiag_t *diag);
#endif

/**
 * Disable the dedicated receiver and remove its HAL configuration. Intended for
 * controlled shutdown/tests; not needed during normal operation.
 */
ErrorCode_e BSP_Jy61_Uart_Abort(void);

/*
 * Internal HAL-callback sinks. The global HAL callbacks in bsp_uart.c dispatch
 * huart3 here, leaving USART1/2 ownership and state machines untouched.
 */
void BSP_Jy61_Uart_OnRxComplete(void);
void BSP_Jy61_Uart_OnError(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_JY61_UART_H */
