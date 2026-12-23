#include "test_framework.h"
#include "bsp_jy61_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"

static void fresh(void)
{
    (void)BSP_Jy61_Uart_Abort();
    fake_uart_reset();
}

static void receive_byte(uint8_t byte)
{
    fake_usart3_inject_rx(byte);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_rx_callback_calls > 0, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
}

static void test_uninitialized_and_init_failures(void)
{
    BSP_Jy61_UartStats_t stats;
    uint8_t byte;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&byte), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(NULL), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(NULL), ERR_INVALID_PARAM);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_irq_calls, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Abort(), ERR_OK);

    fresh();
    fake_usart3_init_result = HAL_ERROR;
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_hal_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_it_calls, 0);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.init_failures, 1U);

    /* Host fake returns to BSP after HAL error; a later call can initialize. */
    fake_usart3_init_result = HAL_OK;
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 2);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.init_failures, 1U);

    fresh();
    fake_usart3_receive_fail_remaining = 1;
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_it_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_deinit_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_it_calls, 2);
}

static void test_success_rx_fifo_and_idempotence(void)
{
    static const uint8_t bytes[] = {0x55U, 0x51U, 0x00U, 0x80U, 0xA5U};
    uint8_t got;
    BSP_Jy61_UartStats_t stats;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_hal_init_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_it_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enable_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_last_preempt_priority, 3U);
    TEST_ASSERT_EQ_INT(fake_usart3_last_sub_priority, 0U);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_clear_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_abort_receive_calls, 0);

    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    for (size_t i = 0U; i < sizeof(bytes); ++i) { receive_byte(bytes[i]); }
    TEST_ASSERT_EQ_INT(fake_usart3_receive_it_calls, 1 + (int)sizeof(bytes));
    TEST_ASSERT_EQ_INT(fake_usart3_irq_calls, sizeof(bytes));
    for (size_t i = 0U; i < sizeof(bytes); ++i) {
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
        TEST_ASSERT_EQ_INT(got, bytes[i]);
    }
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, sizeof(bytes));
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 0U);
    TEST_ASSERT_EQ_INT(stats.rx_restart_failures, 0U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 0U);
}

static void test_ring_full_marks_pre_break_stale_and_recovers(void)
{
    BSP_Jy61_UartStats_t stats;
    uint8_t got;
    const uint32_t effective = BSP_JY61_UART_RX_RING_SIZE - 1U;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    for (uint32_t i = 0U; i < effective; ++i) { receive_byte((uint8_t)(i ^ 0x5AU)); }
    receive_byte(0xEEU); /* dropped, but the receiver rearms and stays live */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, effective + 1U);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 0U);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, 0U);
    /* All unread bytes predate the loss; one pop rejects them without returning. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, effective);
    receive_byte(0x77U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
    TEST_ASSERT_EQ_INT(got, 0x77U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_received, effective + 2U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, effective);
}

static void test_isr_rearm_failure_and_main_recovery(void)
{
    uint8_t got;
    BSP_Jy61_UartStats_t stats;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    fake_usart3_receive_fail_remaining = 1;
    fake_usart3_inject_rx(0xA1U);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_rx_callback_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 0);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_restart_failures, 1U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_abort_receive_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetError(), ERR_OK);
    /* The byte queued before the failed rearm belongs to the broken stream. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, 1U);
    receive_byte(0xB2U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
    TEST_ASSERT_EQ_INT(got, 0xB2U);
}

static void test_overrun_recovery_and_retry_after_failed_rearm(void)
{
    uint8_t got;
    BSP_Jy61_UartStats_t stats;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    fake_usart3_inject_error(HAL_UART_ERROR_ORE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_error_callback_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 0);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);

    /* First recovery attempt cannot rearm; state stays faulted/local and retry works. */
    fake_usart3_receive_fail_remaining = 1;
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart3_abort_receive_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 0);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_abort_receive_calls, 2);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 1);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 2U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    receive_byte(0xC3U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
    TEST_ASSERT_EQ_INT(got, 0xC3U);
}

static void test_multiple_overflows_advance_epoch_and_recover(void)
{
    BSP_Jy61_UartStats_t stats;
    uint8_t got;
    const uint32_t effective = BSP_JY61_UART_RX_RING_SIZE - 1U;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    for (uint32_t i = 0U; i < effective; ++i) { receive_byte((uint8_t)i); }
    for (uint32_t i = 1U; i <= 6U; ++i) {
        receive_byte((uint8_t)(0xE0U + i));
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
        TEST_ASSERT_EQ_INT(stats.data_loss_epoch, i);
        TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, i);
        TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    }
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, effective);
    for (uint8_t i = 0U; i < 3U; ++i) {
        receive_byte((uint8_t)(0x30U + i));
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
        TEST_ASSERT_EQ_INT(got, (uint8_t)(0x30U + i));
    }
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 6U);
    TEST_ASSERT_EQ_INT(stats.rx_received, effective + 6U + 3U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, effective);
}

static void test_stats_snapshot_critical_section_is_short_and_hal_safe(void)
{
    BSP_Jy61_UartStats_t stats;
    uint8_t got;
    int disable_before;
    int restore_before;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_irq_masked, 0);
    TEST_ASSERT_EQ_INT(fake_irq_disable_calls, fake_irq_restore_calls);
    disable_before = fake_irq_disable_calls;
    restore_before = fake_irq_restore_calls;
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_irq_disable_calls, disable_before + 1);
    TEST_ASSERT_EQ_INT(fake_irq_restore_calls, restore_before + 1);
    TEST_ASSERT_EQ_INT(fake_irq_masked, 0);
    TEST_ASSERT_EQ_INT(stats.rx_received, 0U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 0U);

    /* Empty pop uses only a short saved-PRIMASK guard and restores it. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(fake_irq_masked, 0);
    TEST_ASSERT_EQ_INT(fake_irq_disable_calls, fake_irq_restore_calls);
    TEST_ASSERT_EQ_INT(fake_usart3_hal_calls_while_masked, 0);

    receive_byte(0xA5U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, 1U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 0U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
    TEST_ASSERT_EQ_INT(got, 0xA5U);

    fake_usart3_inject_error(HAL_UART_ERROR_ORE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, 1U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(fake_irq_masked, 0);
    TEST_ASSERT_EQ_INT(fake_irq_disable_calls, fake_irq_restore_calls);
    TEST_ASSERT_EQ_INT(fake_usart3_hal_calls_while_masked, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_irq_masked, 0);
    TEST_ASSERT_EQ_INT(fake_irq_disable_calls, fake_irq_restore_calls);
    TEST_ASSERT_EQ_INT(fake_usart3_hal_calls_while_masked, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 0U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);
}

static int s_adversarial_hook_calls;

static void adversarial_refill_on_unmask(void)
{
    /*
     * Runs in every interrupt-enabled window while ReadByte discards a stale
     * item. One byte refills the just-freed slot with the old epoch; the next
     * byte overflows and advances the epoch again. An unbounded implementation
     * can therefore be kept busy indefinitely by the ISR.
     */
    ++s_adversarial_hook_calls;
    fake_usart3_inject_rx((uint8_t)0x80U);
    BSP_Jy61_Uart_IrqHandler();
    fake_usart3_inject_rx((uint8_t)0x81U);
    BSP_Jy61_Uart_IrqHandler();
}

static void test_readbyte_stale_budget_bounds_work_under_repeated_refill(void)
{
    BSP_Jy61_UartStats_t stats;
    static const uint8_t new_bytes[] = {0x55U, 0x51U, 0x34U, 0x12U};
    uint8_t got = 0U;
    const uint32_t budget = BSP_JY61_UART_READ_MAX_STALE_DISCARDS;

    TEST_ASSERT_EQ_INT(budget, BSP_JY61_UART_RX_RING_SIZE - 1U);
    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    for (uint32_t i = 0U; i < (BSP_JY61_UART_RX_RING_SIZE - 1U); ++i) {
        receive_byte((uint8_t)i);
    }
    receive_byte(0xEEU); /* old epoch entries remain; current epoch is now 1 */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 128U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, 0U);

    s_adversarial_hook_calls = 0;
    fake_irq_on_unmask = adversarial_refill_on_unmask;
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    fake_irq_on_unmask = NULL;
    /* Exactly the budget, even though the ISR refilled on every restore. */
    TEST_ASSERT_EQ_INT(s_adversarial_hook_calls, budget);
    TEST_ASSERT_EQ_INT(fake_irq_masked, 0);
    TEST_ASSERT_EQ_INT(fake_irq_disable_calls, fake_irq_restore_calls);
    TEST_ASSERT_EQ_INT(fake_usart3_hal_calls_while_masked, 0);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, budget);
    TEST_ASSERT_EQ_INT(stats.rx_received, 128U + (2U * budget));
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U + budget);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U + budget);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);

    /* A second call resumes from saved tail and consumes only its own budget. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, 2U * budget);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U + budget);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U + budget);
    /* The ring is empty now; normal reads resume at the current epoch. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    for (size_t i = 0U; i < sizeof(new_bytes); ++i) { receive_byte(new_bytes[i]); }
    for (size_t i = 0U; i < sizeof(new_bytes); ++i) {
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
        TEST_ASSERT_EQ_INT(got, new_bytes[i]);
    }
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, 128U + (2U * budget) + sizeof(new_bytes));
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U + budget);
}

static void test_hal_error_bits_are_classified_independently_with_modular_wrap(void)
{
    BSP_Jy61_UartStats_t stats;

    memset(&stats, 0, sizeof(stats));
    BSP_Jy61_Uart_RecordHalError(&stats, HAL_UART_ERROR_FE);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);

    memset(&stats, 0, sizeof(stats));
    BSP_Jy61_Uart_RecordHalError(&stats, HAL_UART_ERROR_NE);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);

    memset(&stats, 0, sizeof(stats));
    BSP_Jy61_Uart_RecordHalError(&stats, HAL_UART_ERROR_ORE);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);

    memset(&stats, 0, sizeof(stats));
    BSP_Jy61_Uart_RecordHalError(&stats, HAL_UART_ERROR_PE);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 1U);

    /* One simultaneous callback increments total once and every set class once. */
    memset(&stats, 0, sizeof(stats));
    BSP_Jy61_Uart_RecordHalError(&stats, HAL_UART_ERROR_FE | HAL_UART_ERROR_NE
                                          | HAL_UART_ERROR_ORE | HAL_UART_ERROR_PE);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 1U);
    BSP_Jy61_Uart_RecordHalError(&stats, HAL_UART_ERROR_FE | HAL_UART_ERROR_PE);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 2U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 2U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 2U);

    /* Counters use defined uint32 modulo-2^32 wrap, independently per field. */
    memset(&stats, 0, sizeof(stats));
    stats.uart_errors = UINT32_MAX;
    stats.fe_errors = UINT32_MAX;
    stats.ne_errors = UINT32_MAX - 1U;
    stats.ore_errors = UINT32_MAX;
    stats.pe_errors = UINT32_MAX - 1U;
    BSP_Jy61_Uart_RecordHalError(&stats, HAL_UART_ERROR_FE | HAL_UART_ERROR_NE
                                          | HAL_UART_ERROR_ORE | HAL_UART_ERROR_PE);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, UINT32_MAX);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, UINT32_MAX);
    BSP_Jy61_Uart_RecordHalError(&stats, 0x80000000U); /* unknown bit: total only */
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, UINT32_MAX);
    BSP_Jy61_Uart_RecordHalError(NULL, HAL_UART_ERROR_FE);
}

static void test_error_callback_reads_hal_error_code_and_records_each_bit(void)
{
    BSP_Jy61_UartStats_t stats;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    fake_usart3_inject_error(HAL_UART_ERROR_FE | HAL_UART_ERROR_NE | HAL_UART_ERROR_PE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 0U);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 0U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);

    fake_usart3_inject_error(HAL_UART_ERROR_ORE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 2U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 1U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 2U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 0U);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 2U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 2U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
}

static void check_single_error_class(uint32_t error_bit, unsigned which)
{
    BSP_Jy61_UartStats_t stats;
    uint8_t got;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    fake_usart3_inject_rx((uint8_t)(0x5AU + which));
    fake_usart3_inject_error(error_bit);
    BSP_Jy61_Uart_IrqHandler();
    /* Trap: nested rearm after RxCplt cleared HAL's mutable ErrorCode. */
    TEST_ASSERT_EQ_INT(huart3.ErrorCode, HAL_UART_ERROR_NONE);
    TEST_ASSERT_EQ_INT(fake_usart3_rx_callback_calls > 0, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_error_callback_calls, 1);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_restart_failures, 0U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, which == 0U ? 1U : 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, which == 1U ? 1U : 0U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, which == 2U ? 1U : 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, which == 3U ? 1U : 0U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 0U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 0U);

    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);
    /* The erroneous byte is pre-break data and must never reach the parser. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
    receive_byte((uint8_t)(0xC0U + which));
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
    TEST_ASSERT_EQ_INT(got, (uint8_t)(0xC0U + which));
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, 2U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, 1U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
}

static void test_rxne_with_each_error_preserves_original_bit_through_rearm_clear(void)
{
    check_single_error_class(HAL_UART_ERROR_FE, 0U);
    check_single_error_class(HAL_UART_ERROR_NE, 1U);
    check_single_error_class(HAL_UART_ERROR_ORE, 2U);
    check_single_error_class(HAL_UART_ERROR_PE, 3U);
}

static void test_rxne_with_multiple_error_bits_and_recovery_counters(void)
{
    BSP_Jy61_UartStats_t stats;
    uint8_t got;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    fake_usart3_inject_rx(0xA5U);
    fake_usart3_inject_error(HAL_UART_ERROR_FE | HAL_UART_ERROR_NE
                             | HAL_UART_ERROR_ORE | HAL_UART_ERROR_PE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(huart3.ErrorCode, HAL_UART_ERROR_NONE);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_received, 1U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U); /* total only once */
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 0U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 0U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_restart_failures, 0U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_NOT_FOUND);
}

static void test_snapshot_consumed_and_invalid_falls_back_to_current_error_code(void)
{
    BSP_Jy61_UartStats_t stats;
    uint8_t got;

    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);

    /* First event: RXNE+FE saved then consumed. Recovery restores ErrorCode. */
    fake_usart3_inject_rx(0x11U);
    fake_usart3_inject_error(HAL_UART_ERROR_FE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(huart3.ErrorCode, HAL_UART_ERROR_NONE);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);

    /* Second event differs: must count NE, not leave/reuse previous FE. */
    fake_usart3_inject_rx(0x22U);
    fake_usart3_inject_error(HAL_UART_ERROR_NE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(huart3.ErrorCode, HAL_UART_ERROR_NONE);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 2U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recoveries, 2U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);

    /* Normal completion captures zero -> snapshot invalid, no old bits remain. */
    receive_byte(0x33U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 2U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 3U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 2U);
    /* Earlier error bytes are stale; this normal byte stays ordered behind them. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_ReadByte(&got), ERR_OK);
    TEST_ASSERT_EQ_INT(got, 0x33U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, 2U);

    /* Error without RxCplt (ORE) already uses the fallback path. */
    fake_usart3_inject_error(HAL_UART_ERROR_ORE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 3U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 3U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recovery_attempts, 3U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 3U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 3U);

    /*
     * Invalid/zero snapshot: direct BSP callback with no saved bits and current
     * HAL ErrorCode zero still preserves total-callback semantics only.
     */
    fresh();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    huart3.ErrorCode = HAL_UART_ERROR_NONE;
    BSP_Jy61_Uart_OnError();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.ore_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.pe_errors, 0U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
}

int main(void)
{
    test_uninitialized_and_init_failures();
    test_success_rx_fifo_and_idempotence();
    test_ring_full_marks_pre_break_stale_and_recovers();
    test_isr_rearm_failure_and_main_recovery();
    test_overrun_recovery_and_retry_after_failed_rearm();
    test_multiple_overflows_advance_epoch_and_recover();
    test_stats_snapshot_critical_section_is_short_and_hal_safe();
    test_readbyte_stale_budget_bounds_work_under_repeated_refill();
    test_hal_error_bits_are_classified_independently_with_modular_wrap();
    test_error_callback_reads_hal_error_code_and_records_each_bit();
    test_rxne_with_each_error_preserves_original_bit_through_rearm_clear();
    test_rxne_with_multiple_error_bits_and_recovery_counters();
    test_snapshot_consumed_and_invalid_falls_back_to_current_error_code();
    TEST_SUMMARY();
}
