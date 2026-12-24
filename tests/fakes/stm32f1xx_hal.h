/* Host-side TIM3 PWM register model. It is not a substitute for the STM32 HAL. */
#ifndef TEST_STM32_HAL_H
#define TEST_STM32_HAL_H
#include <stdbool.h>
#include <stdint.h>

typedef enum { HAL_OK, HAL_ERROR, HAL_BUSY, HAL_TIMEOUT } HAL_StatusTypeDef;

typedef struct {
    uint32_t compare[4];        /* CCR read/write with OCxPE enabled: preload */
    uint32_t active_compare[4]; /* effective/shadow CCR used by PWM comparison */
    uint32_t CCER;              /* CC1E..CC4E output enables */
    uint32_t SR;                /* UIF */
    uint32_t CR1;               /* CEN */
    uint32_t CNT;               /* counter, in the current 1 us timer ticks */
} TIM_TypeDef;

typedef struct {
    TIM_TypeDef *Instance;
    uint8_t ChannelState[4];    /* 0 = READY, 1 = BUSY, as used by PWM_Start */
} TIM_HandleTypeDef;

typedef struct {
    uint32_t SR;
    uint32_t DR;
    uint32_t BRR;
    uint32_t CR1;
    uint32_t CR2;
    uint32_t CR3;
} USART_TypeDef;

typedef struct { uint32_t CR; uint32_t CFGR; } RCC_TypeDef;
typedef struct { uint32_t CRH; uint32_t IDR; } GPIO_TypeDef;

typedef struct {
    uint32_t BaudRate;
    uint32_t WordLength;
    uint32_t StopBits;
    uint32_t Parity;
    uint32_t Mode;
    uint32_t HwFlowCtl;
    uint32_t OverSampling;
} UART_InitTypeDef;

typedef struct {
    USART_TypeDef *Instance;
    uint32_t ErrorCode;
    uint32_t gState;
    UART_InitTypeDef Init;
    uint8_t *pTxBuffPtr;
    uint16_t TxXferCount;
} UART_HandleTypeDef;

typedef enum { USART1_IRQn = 37, USART2_IRQn = 38, USART3_IRQn = 39 } IRQn_Type;

#define HAL_UART_ERROR_NONE 0U
#define HAL_UART_ERROR_PE   0x01U
#define HAL_UART_ERROR_NE   0x02U
#define HAL_UART_ERROR_FE   0x04U
#define HAL_UART_ERROR_ORE  0x08U

extern TIM_TypeDef fake_tim3;
extern TIM_HandleTypeDef htim3;
extern bool fake_clock_enabled;
extern USART_TypeDef fake_usart2_regs;
extern USART_TypeDef fake_usart1_regs;
extern USART_TypeDef fake_usart3_regs;
extern RCC_TypeDef fake_rcc_regs;
extern GPIO_TypeDef fake_gpiob_regs;
extern UART_HandleTypeDef huart1;
extern UART_HandleTypeDef huart2;
extern UART_HandleTypeDef huart3;
#define USART2 (&fake_usart2_regs)
#define USART1 (&fake_usart1_regs)
#define USART3 (&fake_usart3_regs)
#define RCC (&fake_rcc_regs)
#define GPIOB (&fake_gpiob_regs)
#define USART_SR_PE   0x00000001U
#define USART_SR_FE   0x00000002U
#define USART_SR_NE   0x00000004U
#define USART_SR_ORE  0x00000008U
#define USART_SR_RXNE 0x00000020U
#define UART_MODE_TX_RX 0x0000000CU
#define FAKE_UART_STATE_READY      0x20U
#define FAKE_UART_STATE_BUSY_TX    0x21U
/* Production checks the real HAL state constant; the Fake uses the same value. */
#define HAL_UART_STATE_READY       FAKE_UART_STATE_READY

/* Call accounting and explicit failure injection for the BSP tests. */
extern int fake_pwm_starts;
extern int fake_pwm_stops;
extern unsigned fake_pwm_start_mask;
extern unsigned fake_pwm_stop_mask;
extern unsigned fake_pwm_ever_start_mask;
extern unsigned fake_pwm_ever_stop_mask;
extern uint32_t fake_pwm_start_active[4];
extern int fake_pwm_fail_start;
extern int fake_pwm_fail_stop;
extern int fake_pwm_forced_updates;
extern int fake_pwm_natural_updates;
extern int fake_pwm_updates_while_enabled;
extern bool fake_pwm_block_updates;
extern uint32_t fake_pwm_tick_ms;

#define TIM3 (&fake_tim3)
#define TIM_CHANNEL_1 0U
#define TIM_CHANNEL_2 4U
#define TIM_CHANNEL_3 8U
#define TIM_CHANNEL_4 12U

#define TIM_CCER_CC1E 0x0001U
#define TIM_CCER_CC2E 0x0010U
#define TIM_CCER_CC3E 0x0100U
#define TIM_CCER_CC4E 0x1000U
#define TIM_CCER_CCxE_MASK (TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E | TIM_CCER_CC4E)
#define TIM_CCER_CC1NE 0x0004U
#define TIM_CCER_CC2NE 0x0040U
#define TIM_CCER_CC3NE 0x0400U
#define TIM_CCER_CCxNE_MASK (TIM_CCER_CC1NE | TIM_CCER_CC2NE | TIM_CCER_CC3NE)
#define TIM_FLAG_UPDATE 0x0001U
#define TIM_EVENTSOURCE_UPDATE 0x0001U
#define TIM_CR1_CEN 0x0001U

/* Current TIM3/CubeMX setting: 1 MHz counter, ARR=3002, 3003 ticks per frame. */
#define FAKE_PWM_TICKS_PER_MS 1000U
#define FAKE_PWM_PERIOD_TICKS 3003U

#define __HAL_RCC_TIM3_IS_CLK_ENABLED() (fake_clock_enabled)
#define __HAL_TIM_SET_COMPARE(__HANDLE__, __CHANNEL__, __VALUE__) \
    ((__HANDLE__)->Instance->compare[(__CHANNEL__) / 4U] = (__VALUE__))
#define __HAL_TIM_GET_FLAG(__HANDLE__, __FLAG__) \
    ((((__HANDLE__)->Instance->SR) & (__FLAG__)) == (__FLAG__))
#define __HAL_TIM_CLEAR_FLAG(__HANDLE__, __FLAG__) \
    ((__HANDLE__)->Instance->SR &= ~(__FLAG__))

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *handle, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *handle, uint32_t channel);
HAL_StatusTypeDef HAL_TIM_GenerateEvent(TIM_HandleTypeDef *htim, uint32_t EventSource);
uint32_t HAL_GetTick(void);

/* Minimal USART2 HAL/IRQ model used by test_bsp_uart and test_app_link. */
HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *huart);
HAL_StatusTypeDef HAL_UART_DeInit(UART_HandleTypeDef *huart);
HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *huart, uint8_t *pData, uint16_t Size);
HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size);
HAL_StatusTypeDef HAL_UART_AbortReceive(UART_HandleTypeDef *huart);
HAL_StatusTypeDef HAL_UART_AbortTransmit(UART_HandleTypeDef *huart);
void HAL_UART_IRQHandler(UART_HandleTypeDef *huart);
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart);
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *huart);
void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart);

void HAL_NVIC_SetPriority(IRQn_Type IRQn, uint32_t PreemptPriority, uint32_t SubPriority);
void HAL_NVIC_EnableIRQ(IRQn_Type IRQn);
void HAL_NVIC_DisableIRQ(IRQn_Type IRQn);
void HAL_NVIC_ClearPendingIRQ(IRQn_Type IRQn);
uint32_t HAL_RCC_GetPCLK1Freq(void);

/* Host model for the Cortex-M PRIMASK intrinsics used by short critical sections. */
extern bool fake_irq_masked;
extern int fake_irq_disable_calls;
extern int fake_irq_restore_calls;
extern void (*fake_irq_on_unmask)(void);
uint32_t __get_PRIMASK(void);
void __disable_irq(void);
void __set_PRIMASK(uint32_t primask);

extern int fake_uart_mx_init_calls;
extern int fake_uart_hal_init_calls;
extern int fake_uart_deinit_calls;
extern int fake_uart_receive_it_calls;
extern int fake_uart_abort_calls;
extern int fake_uart_irq_calls;
extern int fake_uart_nvic_enable_calls;
extern int fake_uart_nvic_disable_calls;
extern int fake_uart_nvic_clear_calls;
extern int fake_uart_rx_callback_calls;
extern int fake_uart_error_callback_calls;
extern bool fake_uart_nvic_enabled;
extern uint32_t fake_uart_last_preempt_priority;
extern uint32_t fake_uart_last_sub_priority;
extern bool fake_uart_receive_armed;
extern HAL_StatusTypeDef fake_uart_init_result;
extern HAL_StatusTypeDef fake_uart_abort_result;
extern int fake_uart_receive_fail_remaining;

void fake_uart_reset(void);
void fake_uart_inject_rx(uint8_t byte);
void fake_uart_inject_error(uint32_t error_code);

/* Dedicated USART3 JY61P receive model. */
extern int fake_usart3_mx_init_calls;
extern int fake_usart3_hal_init_calls;
extern int fake_usart3_receive_it_calls;
extern int fake_usart3_abort_receive_calls;
extern int fake_usart3_deinit_calls;
extern int fake_usart3_irq_calls;
extern int fake_usart3_rx_callback_calls;
extern int fake_usart3_error_callback_calls;
extern int fake_usart3_nvic_enable_calls;
extern int fake_usart3_nvic_disable_calls;
extern int fake_usart3_nvic_clear_calls;
extern bool fake_usart3_nvic_enabled;
extern bool fake_usart3_receive_armed;
extern uint32_t fake_usart3_last_preempt_priority;
extern uint32_t fake_usart3_last_sub_priority;
extern HAL_StatusTypeDef fake_usart3_init_result;
extern HAL_StatusTypeDef fake_usart3_abort_result;
extern int fake_usart3_receive_fail_remaining;
extern int fake_usart3_hal_calls_while_masked;
extern uint32_t fake_pclk1_hz;
extern uint32_t fake_usart3_dr_reads;
extern uint32_t fake_usart3_dr_reads_at_hal_entry;
void fake_usart3_inject_rx(uint8_t byte);
void fake_usart3_inject_error(uint32_t error_code);
void fake_usart3_reset_rx_state(void);
void fake_uart_clear_error_sequence(UART_HandleTypeDef *huart);
#define __HAL_UART_CLEAR_OREFLAG(__HANDLE__) \
    do { fake_uart_clear_error_sequence((__HANDLE__)); } while (0)

#define FAKE_UART1_TX_CAPTURE_CAPACITY 1024U
extern int fake_usart1_mx_init_calls;
extern int fake_usart1_hal_init_calls;
extern int fake_usart1_tx_start_calls;
extern int fake_usart1_tx_irq_calls;
extern int fake_usart1_tx_complete_calls;
extern int fake_usart1_tx_busy_calls;
extern int fake_usart1_force_busy_remaining;
extern int fake_usart1_complete_during_start_remaining;
extern int fake_usart1_nvic_enable_calls;
extern int fake_usart1_nvic_disable_calls;
extern int fake_usart1_nvic_clear_calls;
extern bool fake_usart1_nvic_enabled;
extern uint32_t fake_usart1_last_preempt_priority;
extern uint32_t fake_usart1_last_sub_priority;
extern HAL_StatusTypeDef fake_debug_init_result;
extern uint8_t fake_usart1_tx_captured[FAKE_UART1_TX_CAPTURE_CAPACITY];
extern uint32_t fake_usart1_tx_captured_count;
void fake_uart1_reset_capture(void);
void fake_uart1_inject_error(uint32_t error_code);

#define FAKE_UART2_TX_CAPTURE_CAPACITY 512U
extern int fake_usart2_tx_start_calls;
extern int fake_usart2_tx_irq_calls;
extern int fake_usart2_tx_complete_calls;
extern int fake_usart2_tx_busy_calls;
extern int fake_usart2_force_busy_remaining;
extern int fake_usart2_complete_during_start_remaining;
extern int fake_usart2_force_error_remaining;
extern int fake_uart_abort_tx_calls;
extern uint8_t fake_usart2_tx_captured[FAKE_UART2_TX_CAPTURE_CAPACITY];
extern uint32_t fake_usart2_tx_captured_count;
void fake_uart2_reset_capture(void);

/* Reset all fake MCU state, including htim3.Instance and the TIM3 clock. */
void fake_pwm_reset(void);
/* Simulate completed MX_TIM3_Init: all channels preloaded/active at 1500, outputs off. */
void fake_pwm_make_ready(void);
/* Simulate a natural TIM3 update event: all four preloads become effective. */
void fake_pwm_natural_update(void);
/* Advance HAL tick by ms; a running TIM3 advances CNT and wraps at the period. */
void fake_pwm_advance_ms(uint32_t ms);
/* Clear per-test call accounting while preserving the simulated hardware state. */
void fake_pwm_clear_calls(void);
#endif
