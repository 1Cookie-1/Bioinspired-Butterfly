/* Host model of the USART1 TX / USART2 RX HAL calls used by bsp_uart.c. */
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <string.h>

USART_TypeDef fake_usart1_regs;
USART_TypeDef fake_usart2_regs;
USART_TypeDef fake_usart3_regs;
RCC_TypeDef fake_rcc_regs;
GPIO_TypeDef fake_gpiob_regs;
UART_HandleTypeDef huart1;
UART_HandleTypeDef huart2;
UART_HandleTypeDef huart3;
uint32_t fake_pclk1_hz;
uint32_t fake_usart3_dr_reads;
uint32_t fake_usart3_dr_reads_at_hal_entry;

bool fake_irq_masked;
int fake_irq_disable_calls;
int fake_irq_restore_calls;
void (*fake_irq_on_unmask)(void);

uint32_t __get_PRIMASK(void) { return fake_irq_masked ? 1U : 0U; }
void __disable_irq(void)
{
    ++fake_irq_disable_calls;
    fake_irq_masked = true;
}
void __set_PRIMASK(uint32_t primask)
{
    bool was_masked = fake_irq_masked;
    void (*hook)(void);

    ++fake_irq_restore_calls;
    fake_irq_masked = (primask & 1U) != 0U;
    hook = fake_irq_on_unmask;
    if (was_masked && !fake_irq_masked && hook != NULL) { hook(); }
}

int fake_usart3_mx_init_calls;
int fake_usart3_hal_init_calls;
int fake_usart3_receive_it_calls;
int fake_usart3_abort_receive_calls;
int fake_usart3_deinit_calls;
int fake_usart3_irq_calls;
int fake_usart3_rx_callback_calls;
int fake_usart3_error_callback_calls;
int fake_usart3_nvic_enable_calls;
int fake_usart3_nvic_disable_calls;
int fake_usart3_nvic_clear_calls;
bool fake_usart3_nvic_enabled;
bool fake_usart3_receive_armed;
uint32_t fake_usart3_last_preempt_priority;
uint32_t fake_usart3_last_sub_priority;
HAL_StatusTypeDef fake_usart3_init_result;
HAL_StatusTypeDef fake_usart3_abort_result;
int fake_usart3_receive_fail_remaining;
int fake_usart3_hal_calls_while_masked;

int fake_uart_mx_init_calls;
int fake_uart_hal_init_calls;
int fake_uart_deinit_calls;
int fake_uart_receive_it_calls;
int fake_uart_abort_calls;
int fake_uart_irq_calls;
int fake_uart_nvic_enable_calls;
int fake_uart_nvic_disable_calls;
int fake_uart_nvic_clear_calls;
int fake_uart_rx_callback_calls;
int fake_uart_error_callback_calls;
bool fake_uart_nvic_enabled;
uint32_t fake_uart_last_preempt_priority;
uint32_t fake_uart_last_sub_priority;
bool fake_uart_receive_armed;
HAL_StatusTypeDef fake_uart_init_result;
HAL_StatusTypeDef fake_uart_abort_result;
int fake_uart_receive_fail_remaining;

int fake_usart1_mx_init_calls;
int fake_usart1_hal_init_calls;
int fake_usart1_tx_start_calls;
int fake_usart1_tx_irq_calls;
int fake_usart1_tx_complete_calls;
int fake_usart1_tx_busy_calls;
int fake_usart1_force_busy_remaining;
int fake_usart1_complete_during_start_remaining;
int fake_usart1_nvic_enable_calls;
int fake_usart1_nvic_disable_calls;
int fake_usart1_nvic_clear_calls;
bool fake_usart1_nvic_enabled;
uint32_t fake_usart1_last_preempt_priority;
uint32_t fake_usart1_last_sub_priority;
HAL_StatusTypeDef fake_debug_init_result;
uint8_t fake_usart1_tx_captured[FAKE_UART1_TX_CAPTURE_CAPACITY];
uint32_t fake_usart1_tx_captured_count;

int fake_usart2_tx_start_calls;
int fake_usart2_tx_irq_calls;
int fake_usart2_tx_complete_calls;
int fake_usart2_tx_busy_calls;
int fake_usart2_force_busy_remaining;
int fake_usart2_complete_during_start_remaining;
int fake_usart2_force_error_remaining;
int fake_uart_abort_tx_calls;
uint8_t fake_usart2_tx_captured[FAKE_UART2_TX_CAPTURE_CAPACITY];
uint32_t fake_usart2_tx_captured_count;

static uint8_t *s_rx_ptr;
static uint16_t s_rx_count;
static bool s_rx_pending;
static uint8_t s_rx_pending_byte;
static uint32_t s_error_pending;
static uint32_t s_tx_error_pending;
static uint8_t *s_jy_rx_ptr;
static uint16_t s_jy_rx_count;
static bool s_jy_rx_pending;
static uint8_t s_jy_rx_pending_byte;
static uint32_t s_jy_error_pending;

void fake_usart3_reset_rx_state(void)
{
    s_jy_rx_ptr = NULL;
    s_jy_rx_count = 0U;
    s_jy_rx_pending = false;
    s_jy_rx_pending_byte = 0U;
    s_jy_error_pending = 0U;
    fake_usart3_regs.SR &= ~(USART_SR_RXNE | USART_SR_PE | USART_SR_FE
                              | USART_SR_NE | USART_SR_ORE);
}

void fake_uart1_reset_capture(void)
{
    fake_usart1_tx_start_calls = 0;
    fake_usart1_tx_irq_calls = 0;
    fake_usart1_tx_complete_calls = 0;
    fake_usart1_tx_busy_calls = 0;
    fake_usart1_force_busy_remaining = 0;
    fake_usart1_complete_during_start_remaining = 0;
    fake_usart1_tx_captured_count = 0U;
    memset(fake_usart1_tx_captured, 0, sizeof(fake_usart1_tx_captured));
    s_tx_error_pending = 0U;
}

void fake_uart2_reset_capture(void)
{
    fake_usart2_tx_start_calls = 0;
    fake_usart2_tx_irq_calls = 0;
    fake_usart2_tx_complete_calls = 0;
    fake_usart2_tx_busy_calls = 0;
    fake_usart2_force_busy_remaining = 0;
    fake_usart2_complete_during_start_remaining = 0;
    fake_usart2_force_error_remaining = 0;
    fake_usart2_tx_captured_count = 0U;
    memset(fake_usart2_tx_captured, 0, sizeof(fake_usart2_tx_captured));
}

void fake_uart_reset(void)
{
    fake_irq_masked = false;
    fake_irq_disable_calls = 0;
    fake_irq_restore_calls = 0;
    fake_irq_on_unmask = NULL;
    memset(&fake_usart1_regs, 0, sizeof(fake_usart1_regs));
    memset(&fake_usart2_regs, 0, sizeof(fake_usart2_regs));
    memset(&fake_usart3_regs, 0, sizeof(fake_usart3_regs));
    memset(&huart1, 0, sizeof(huart1));
    memset(&huart2, 0, sizeof(huart2));
    memset(&huart3, 0, sizeof(huart3));
    fake_rcc_regs.CR = 0x03030083U;
    fake_rcc_regs.CFGR = 0x0000001AU;
    fake_gpiob_regs.CRH = 0x444444B4U;
    fake_gpiob_regs.IDR = 0x0000FFFFU;
    fake_pclk1_hz = 36000000U;
    fake_usart3_dr_reads = 0U;
    fake_usart3_dr_reads_at_hal_entry = 0U;
    fake_uart_mx_init_calls = 0;
    fake_uart_hal_init_calls = 0;
    fake_uart_deinit_calls = 0;
    fake_uart_receive_it_calls = 0;
    fake_uart_abort_calls = 0;
    fake_uart_abort_tx_calls = 0;
    fake_uart_irq_calls = 0;
    fake_uart_nvic_enable_calls = 0;
    fake_uart_nvic_disable_calls = 0;
    fake_uart_nvic_clear_calls = 0;
    fake_uart_rx_callback_calls = 0;
    fake_uart_error_callback_calls = 0;
    fake_uart_nvic_enabled = false;
    fake_uart_last_preempt_priority = UINT32_MAX;
    fake_uart_last_sub_priority = UINT32_MAX;
    fake_uart_receive_armed = false;
    fake_uart_init_result = HAL_OK;
    fake_uart_abort_result = HAL_OK;
    fake_uart_receive_fail_remaining = 0;
    s_rx_ptr = NULL;
    s_rx_count = 0U;
    s_rx_pending = false;
    s_rx_pending_byte = 0U;
    s_error_pending = 0U;
    s_tx_error_pending = 0U;
    fake_usart3_mx_init_calls = 0;
    fake_usart3_hal_init_calls = 0;
    fake_usart3_receive_it_calls = 0;
    fake_usart3_abort_receive_calls = 0;
    fake_usart3_deinit_calls = 0;
    fake_usart3_irq_calls = 0;
    fake_usart3_rx_callback_calls = 0;
    fake_usart3_error_callback_calls = 0;
    fake_usart3_nvic_enable_calls = 0;
    fake_usart3_nvic_disable_calls = 0;
    fake_usart3_nvic_clear_calls = 0;
    fake_usart3_nvic_enabled = false;
    fake_usart3_receive_armed = false;
    fake_usart3_last_preempt_priority = UINT32_MAX;
    fake_usart3_last_sub_priority = UINT32_MAX;
    fake_usart3_init_result = HAL_OK;
    fake_usart3_abort_result = HAL_OK;
    fake_usart3_receive_fail_remaining = 0;
    fake_usart3_hal_calls_while_masked = 0;
    fake_usart3_reset_rx_state();

    fake_usart1_mx_init_calls = 0;
    fake_usart1_hal_init_calls = 0;
    fake_usart1_nvic_enable_calls = 0;
    fake_usart1_nvic_disable_calls = 0;
    fake_usart1_nvic_clear_calls = 0;
    fake_usart1_nvic_enabled = false;
    fake_usart1_last_preempt_priority = UINT32_MAX;
    fake_usart1_last_sub_priority = UINT32_MAX;
    fake_debug_init_result = HAL_OK;
    fake_uart1_reset_capture();
    fake_uart2_reset_capture();
}

void fake_uart_inject_rx(uint8_t byte)
{
    s_rx_pending_byte = byte;
    s_rx_pending = true;
}

void fake_uart_inject_error(uint32_t error_code)
{
    s_error_pending |= error_code;
}

void fake_usart3_inject_rx(uint8_t byte)
{
    s_jy_rx_pending_byte = byte;
    s_jy_rx_pending = true;
    fake_usart3_regs.SR |= USART_SR_RXNE;
}

void fake_usart3_inject_error(uint32_t error_code)
{
    s_jy_error_pending |= error_code;
    /* HAL_UART_ERROR_* are ErrorCode masks, not the differently numbered SR bits. */
    if ((error_code & HAL_UART_ERROR_NE) != 0U) { fake_usart3_regs.SR |= USART_SR_NE; }
    if ((error_code & HAL_UART_ERROR_FE) != 0U) { fake_usart3_regs.SR |= USART_SR_FE; }
    if ((error_code & HAL_UART_ERROR_ORE) != 0U) { fake_usart3_regs.SR |= USART_SR_ORE; }
    if ((error_code & HAL_UART_ERROR_PE) != 0U) { fake_usart3_regs.SR |= USART_SR_PE; }
}

void fake_uart_clear_error_sequence(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        /* F1: reading SR followed by DR clears RXNE and PE/FE/NE/ORE. */
        ++fake_usart3_dr_reads;
        fake_usart3_regs.SR &= ~(USART_SR_RXNE | USART_SR_PE | USART_SR_FE
                                  | USART_SR_NE | USART_SR_ORE);
    }
}

uint32_t HAL_RCC_GetPCLK1Freq(void)
{
    return fake_pclk1_hz;
}

void fake_uart1_inject_error(uint32_t error_code)
{
    s_tx_error_pending |= error_code;
}

void MX_USART1_UART_Init(void)
{
    ++fake_usart1_mx_init_calls;
    huart1.Instance = USART1;
    (void)HAL_UART_Init(&huart1);
}

void MX_USART2_UART_Init(void)
{
    ++fake_uart_mx_init_calls;
    huart2.Instance = USART2;
    (void)HAL_UART_Init(&huart2);
}

void MX_USART3_UART_Init(void)
{
    ++fake_usart3_mx_init_calls;
    huart3.Instance = USART3;
    huart3.Init.BaudRate = 9600U;
    huart3.Init.WordLength = 0U;      /* UART_WORDLENGTH_8B */
    huart3.Init.StopBits = 0U;        /* UART_STOPBITS_1 */
    huart3.Init.Parity = 0U;          /* UART_PARITY_NONE */
    huart3.Init.Mode = UART_MODE_TX_RX;
    huart3.Init.HwFlowCtl = 0U;       /* UART_HWCONTROL_NONE */
    huart3.Init.OverSampling = 0U;    /* UART_OVERSAMPLING_16 */
    (void)HAL_UART_Init(&huart3);
}

HAL_StatusTypeDef HAL_UART_Init(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        if (fake_irq_masked) { ++fake_usart3_hal_calls_while_masked; }
        ++fake_usart3_hal_init_calls;
        if (fake_usart3_init_result == HAL_OK) {
            huart->Instance = USART3;
            huart->ErrorCode = HAL_UART_ERROR_NONE;
            huart->gState = FAKE_UART_STATE_READY;
            fake_usart3_regs.CR1 = 0x00002000U | huart->Init.Mode
                                    | huart->Init.WordLength | huart->Init.Parity
                                    | huart->Init.OverSampling;
            fake_usart3_regs.CR2 = huart->Init.StopBits & 0x00003000U;
            fake_usart3_regs.CR3 = huart->Init.HwFlowCtl & 0x00000C00U;
            if (huart->Init.BaudRate != 0U) {
                uint32_t scaled = (fake_pclk1_hz * 25U) / (4U * huart->Init.BaudRate);
                uint32_t mantissa = scaled / 100U;
                uint32_t fraction = (((scaled - (mantissa * 100U)) * 16U) + 50U) / 100U;
                fake_usart3_regs.BRR = (mantissa << 4U) + fraction;
            }
        }
        return fake_usart3_init_result;
    }
    if (huart == &huart2) {
        ++fake_uart_hal_init_calls;
        if (fake_uart_init_result == HAL_OK) {
            huart->Instance = USART2;
            huart->ErrorCode = HAL_UART_ERROR_NONE;
            huart->gState = FAKE_UART_STATE_READY;
        }
        return fake_uart_init_result;
    }
    if (huart == &huart1) {
        ++fake_usart1_hal_init_calls;
        if (fake_debug_init_result == HAL_OK) {
            huart->Instance = USART1;
            huart->ErrorCode = HAL_UART_ERROR_NONE;
            huart->gState = FAKE_UART_STATE_READY;
        }
        return fake_debug_init_result;
    }
    return HAL_ERROR;
}

HAL_StatusTypeDef HAL_UART_DeInit(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        if (fake_irq_masked) { ++fake_usart3_hal_calls_while_masked; }
        ++fake_usart3_deinit_calls;
        huart->Instance = NULL;
        fake_usart3_receive_armed = false;
        s_jy_rx_ptr = NULL;
        s_jy_rx_count = 0U;
        return HAL_OK;
    }
    if (huart != &huart2) { return HAL_ERROR; }
    ++fake_uart_deinit_calls;
    huart->Instance = NULL;
    fake_uart_receive_armed = false;
    s_rx_ptr = NULL;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Receive_IT(UART_HandleTypeDef *huart, uint8_t *pData, uint16_t Size)
{
    if (huart == &huart3) {
        if (fake_irq_masked) { ++fake_usart3_hal_calls_while_masked; }
        ++fake_usart3_receive_it_calls;
        if (fake_usart3_receive_fail_remaining > 0) {
            --fake_usart3_receive_fail_remaining;
            return HAL_ERROR;
        }
        if (fake_usart3_receive_armed || pData == NULL || Size != 1U) {
            return HAL_ERROR;
        }
        s_jy_rx_ptr = pData;
        s_jy_rx_count = Size;
        fake_usart3_receive_armed = true;
        huart->ErrorCode = HAL_UART_ERROR_NONE;
        return HAL_OK;
    }
    if (huart != &huart2) { return HAL_ERROR; }
    ++fake_uart_receive_it_calls;
    if (fake_uart_receive_fail_remaining > 0) {
        --fake_uart_receive_fail_remaining;
        return HAL_ERROR;
    }
    if (fake_uart_receive_armed || pData == NULL || Size != 1U) { return HAL_ERROR; }
    s_rx_ptr = pData;
    s_rx_count = Size;
    fake_uart_receive_armed = true;
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_Transmit_IT(UART_HandleTypeDef *huart, const uint8_t *pData, uint16_t Size)
{
    if (huart == &huart2) {
        ++fake_usart2_tx_start_calls;
        if (fake_usart2_force_error_remaining > 0) {
            --fake_usart2_force_error_remaining;
            return HAL_ERROR;
        }
        if (fake_usart2_force_busy_remaining > 0) {
            --fake_usart2_force_busy_remaining;
            ++fake_usart2_tx_busy_calls;
            return HAL_BUSY;
        }
        if (huart->gState != FAKE_UART_STATE_READY) {
            ++fake_usart2_tx_busy_calls;
            return HAL_BUSY;
        }
        if (pData == NULL || Size == 0U) { return HAL_ERROR; }
        huart->pTxBuffPtr = (uint8_t *)pData;
        huart->TxXferCount = Size;
        huart->ErrorCode = HAL_UART_ERROR_NONE;
        huart->gState = FAKE_UART_STATE_BUSY_TX;
        if (fake_usart2_complete_during_start_remaining > 0) {
            --fake_usart2_complete_during_start_remaining;
            HAL_UART_IRQHandler(huart);
        }
        return HAL_OK;
    }
    if (huart != &huart1) { return HAL_ERROR; }
    ++fake_usart1_tx_start_calls;
    if (fake_usart1_force_busy_remaining > 0) {
        --fake_usart1_force_busy_remaining;
        ++fake_usart1_tx_busy_calls;
        return HAL_BUSY;
    }
    if (huart->gState != FAKE_UART_STATE_READY) {
        ++fake_usart1_tx_busy_calls;
        return HAL_BUSY;
    }
    if (pData == NULL || Size == 0U) { return HAL_ERROR; }
    huart->pTxBuffPtr = (uint8_t *)pData;
    huart->TxXferCount = Size;
    huart->ErrorCode = HAL_UART_ERROR_NONE;
    huart->gState = FAKE_UART_STATE_BUSY_TX;
    if (fake_usart1_complete_during_start_remaining > 0) {
        --fake_usart1_complete_during_start_remaining;
        HAL_UART_IRQHandler(huart);
    }
    return HAL_OK;
}

HAL_StatusTypeDef HAL_UART_AbortReceive(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        if (fake_irq_masked) { ++fake_usart3_hal_calls_while_masked; }
        ++fake_usart3_abort_receive_calls;
        fake_usart3_receive_armed = false;
        s_jy_rx_ptr = NULL;
        s_jy_rx_count = 0U;
        /* Real F1 AbortReceive disables interrupts/state but does not clear
           ErrorCode; UART_Start_Receive_IT does that on a later successful rearm. */
        return fake_usart3_abort_result;
    }
    if (huart != &huart2) { return HAL_ERROR; }
    ++fake_uart_abort_calls;
    fake_uart_receive_armed = false;
    s_rx_ptr = NULL;
    s_rx_count = 0U;
    if (fake_uart_abort_result == HAL_OK) {
        huart->ErrorCode = HAL_UART_ERROR_NONE;
    }
    return fake_uart_abort_result;
}

HAL_StatusTypeDef HAL_UART_AbortTransmit(UART_HandleTypeDef *huart)
{
    if (huart != &huart2) { return HAL_ERROR; }
    ++fake_uart_abort_tx_calls;
    huart->gState = FAKE_UART_STATE_READY;
    huart->pTxBuffPtr = NULL;
    huart->TxXferCount = 0U;
    return fake_uart_abort_result;
}

void HAL_UART_IRQHandler(UART_HandleTypeDef *huart)
{
    if (huart == &huart3) {
        uint32_t pending_error = s_jy_error_pending;
        bool blocking_error;

        ++fake_usart3_irq_calls;
        fake_usart3_dr_reads_at_hal_entry = fake_usart3_dr_reads;
        /*
         * HAL 1.1.10 sets ErrorCode before UART_Receive_IT. The RX completion
         * callback runs while those bits are live and BSP rearm clears them via
         * HAL_UART_Receive_IT below. Only after that does HAL decide its error
         * branch and call ErrorCallback (using the possibly cleared ErrorCode).
         */
        if (pending_error != 0U) { huart->ErrorCode |= pending_error; }
        if (s_jy_rx_pending && fake_usart3_receive_armed
            && s_jy_rx_ptr != NULL && s_jy_rx_count > 0U) {
            /* HAL_UART_IRQHandler's UART_Receive_IT reads DR: RXNE and the
               associated PE/FE/NE/ORE flags clear on the F1. */
            ++fake_usart3_dr_reads;
            fake_usart3_regs.SR &= ~(USART_SR_RXNE | USART_SR_PE | USART_SR_FE
                                      | USART_SR_NE | USART_SR_ORE);
            *s_jy_rx_ptr = s_jy_rx_pending_byte;
            --s_jy_rx_count;
            s_jy_rx_pending = false;
            if (s_jy_rx_count == 0U) {
                fake_usart3_receive_armed = false;
                s_jy_rx_ptr = NULL;
                ++fake_usart3_rx_callback_calls;
                HAL_UART_RxCpltCallback(huart);
            }
        }
        if (pending_error != 0U) {
            /* HAL checks the post-callback ErrorCode to choose ORE/blocking. */
            blocking_error = (huart->ErrorCode & HAL_UART_ERROR_ORE) != 0U;
            if (blocking_error) {
                fake_usart3_receive_armed = false;
                s_jy_rx_ptr = NULL;
                s_jy_rx_count = 0U;
            }
            ++fake_usart3_error_callback_calls;
            HAL_UART_ErrorCallback(huart);
            /* HAL non-ORE path clears ErrorCode after callback; blocking path
               leaves it for the recovery's Abort/Receive_IT to clear. */
            if (!blocking_error) { huart->ErrorCode = HAL_UART_ERROR_NONE; }
            s_jy_error_pending = 0U;
            s_jy_rx_pending = false;
            return;
        }
        return;
    }
    if (huart == &huart1) {
        ++fake_usart1_tx_irq_calls;
        if (s_tx_error_pending != 0U) {
            huart->ErrorCode |= s_tx_error_pending;
            s_tx_error_pending = 0U;
            ++fake_uart_error_callback_calls;
            HAL_UART_ErrorCallback(huart);
            return;
        }
        if (huart->gState == FAKE_UART_STATE_BUSY_TX
            && huart->pTxBuffPtr != NULL && huart->TxXferCount > 0U) {
            /* Read the pointed-to storage at TXE time to expose premature overwrite. */
            if (fake_usart1_tx_captured_count < FAKE_UART1_TX_CAPTURE_CAPACITY) {
                fake_usart1_tx_captured[fake_usart1_tx_captured_count++] = *huart->pTxBuffPtr;
            }
            ++huart->pTxBuffPtr;
            --huart->TxXferCount;
            if (huart->TxXferCount == 0U) {
                huart->gState = FAKE_UART_STATE_READY;
                ++fake_usart1_tx_complete_calls;
                HAL_UART_TxCpltCallback(huart);
            }
        }
        return;
    }
    if (huart != &huart2) { return; }
    ++fake_uart_irq_calls;

    /* HAL calls the RX-complete callback before the error callback when RXNE is set. */
    if (s_rx_pending && fake_uart_receive_armed && s_rx_ptr != NULL && s_rx_count > 0U) {
        *s_rx_ptr = s_rx_pending_byte;
        --s_rx_count;
        s_rx_pending = false;
        if (s_rx_count == 0U) {
            fake_uart_receive_armed = false;
            s_rx_ptr = NULL;
            ++fake_uart_rx_callback_calls;
            HAL_UART_RxCpltCallback(huart);
        }
    }
    if (s_error_pending != 0U) {
        huart->ErrorCode |= s_error_pending;
        if ((s_error_pending & HAL_UART_ERROR_ORE) != 0U) {
            fake_uart_receive_armed = false;
            s_rx_ptr = NULL;
            s_rx_count = 0U;
        }
        ++fake_uart_error_callback_calls;
        HAL_UART_ErrorCallback(huart);
        s_error_pending = 0U;
        s_rx_pending = false;
        return;
    }

    if (huart->gState == FAKE_UART_STATE_BUSY_TX
        && huart->pTxBuffPtr != NULL && huart->TxXferCount > 0U) {
        if (fake_usart2_tx_captured_count < FAKE_UART2_TX_CAPTURE_CAPACITY) {
            fake_usart2_tx_captured[fake_usart2_tx_captured_count++] = *huart->pTxBuffPtr;
        }
        ++huart->pTxBuffPtr;
        --huart->TxXferCount;
        if (huart->TxXferCount == 0U) {
            huart->gState = FAKE_UART_STATE_READY;
            ++fake_usart2_tx_complete_calls;
            HAL_UART_TxCpltCallback(huart);
        }
    }
}

void HAL_NVIC_SetPriority(IRQn_Type IRQn, uint32_t PreemptPriority, uint32_t SubPriority)
{
    if (IRQn == USART2_IRQn) {
        fake_uart_last_preempt_priority = PreemptPriority;
        fake_uart_last_sub_priority = SubPriority;
    } else if (IRQn == USART1_IRQn) {
        fake_usart1_last_preempt_priority = PreemptPriority;
        fake_usart1_last_sub_priority = SubPriority;
    } else if (IRQn == USART3_IRQn) {
        fake_usart3_last_preempt_priority = PreemptPriority;
        fake_usart3_last_sub_priority = SubPriority;
    }
}

void HAL_NVIC_EnableIRQ(IRQn_Type IRQn)
{
    if (IRQn == USART2_IRQn) {
        ++fake_uart_nvic_enable_calls;
        fake_uart_nvic_enabled = true;
    } else if (IRQn == USART1_IRQn) {
        ++fake_usart1_nvic_enable_calls;
        fake_usart1_nvic_enabled = true;
    } else if (IRQn == USART3_IRQn) {
        ++fake_usart3_nvic_enable_calls;
        fake_usart3_nvic_enabled = true;
    }
}

void HAL_NVIC_DisableIRQ(IRQn_Type IRQn)
{
    if (IRQn == USART2_IRQn) {
        ++fake_uart_nvic_disable_calls;
        fake_uart_nvic_enabled = false;
    } else if (IRQn == USART1_IRQn) {
        ++fake_usart1_nvic_disable_calls;
        fake_usart1_nvic_enabled = false;
    } else if (IRQn == USART3_IRQn) {
        ++fake_usart3_nvic_disable_calls;
        fake_usart3_nvic_enabled = false;
    }
}

void HAL_NVIC_ClearPendingIRQ(IRQn_Type IRQn)
{
    if (IRQn == USART2_IRQn) {
        ++fake_uart_nvic_clear_calls;
    } else if (IRQn == USART1_IRQn) {
        ++fake_usart1_nvic_clear_calls;
    } else if (IRQn == USART3_IRQn) {
        ++fake_usart3_nvic_clear_calls;
    }
}
