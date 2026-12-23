#include "test_framework.h"
#include "bsp_jy61_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"

static void fresh_diag(void)
{
    (void)BSP_Jy61_Uart_Abort();
    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
}

static void test_config_captured_once_and_struct_is_coherent(void)
{
    BSP_Jy61_UartRuntimeDiag_t diag;

    fresh_diag();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(NULL), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
    TEST_ASSERT_EQ_INT(diag.config.valid, 1);
    TEST_ASSERT_EQ_INT(diag.config.pclk1_hz, 36000000U);
    TEST_ASSERT_EQ_INT(diag.config.baud_rate, 9600U);
    TEST_ASSERT_EQ_INT(diag.config.word_length, 0U);
    TEST_ASSERT_EQ_INT(diag.config.stop_bits, 0U);
    TEST_ASSERT_EQ_INT(diag.config.parity, 0U);
    TEST_ASSERT_EQ_INT(diag.config.mode, UART_MODE_TX_RX);
    TEST_ASSERT_EQ_INT(diag.config.hw_flow_ctl, 0U);
    TEST_ASSERT_EQ_INT(diag.config.over_sampling, 0U);
    TEST_ASSERT_EQ_INT(diag.config.brr, 0x0EA6U);
    TEST_ASSERT_EQ_INT(diag.config.cr1, 0x0000200CU);
    TEST_ASSERT_EQ_INT(diag.config.cr2, 0U);
    TEST_ASSERT_EQ_INT(diag.config.cr3, 0U);
    TEST_ASSERT_EQ_INT(diag.config.rcc_cr, 0x03030083U);
    TEST_ASSERT_EQ_INT(diag.config.rcc_cfgr, 0x0000001AU);
    TEST_ASSERT_EQ_INT(diag.config.gpiob_crh, 0x444444B4U);
    TEST_ASSERT_EQ_INT(diag.first_error.valid, 0);
    TEST_ASSERT_EQ_INT(diag.raw_error_events, 0U);

    /* Idempotent Init and runtime register changes must not overwrite the sample. */
    fake_pclk1_hz = 18000000U;
    fake_usart3_regs.BRR = 0x123U;
    fake_usart3_regs.CR1 = 0x456U;
    fake_gpiob_regs.CRH = 0x789U;
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
    TEST_ASSERT_EQ_INT(diag.config.valid, 1);
    TEST_ASSERT_EQ_INT(diag.config.pclk1_hz, 36000000U);
    TEST_ASSERT_EQ_INT(diag.config.brr, 0x0EA6U);
    TEST_ASSERT_EQ_INT(diag.config.cr1, 0x0000200CU);
    TEST_ASSERT_EQ_INT(diag.config.gpiob_crh, 0x444444B4U);
}

static void test_normal_receive_does_not_count_raw_error(void)
{
    BSP_Jy61_UartRuntimeDiag_t diag;

    fresh_diag();
    fake_usart3_inject_rx(0x55U);
    TEST_ASSERT_EQ_INT(USART3->SR, USART_SR_RXNE);
    /* Getter is read-only: flag remains and no DR access happens. */
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
    TEST_ASSERT_EQ_INT(USART3->SR, USART_SR_RXNE);
    TEST_ASSERT_EQ_INT(fake_usart3_dr_reads, 0U);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_dr_reads_at_hal_entry, 0U);
    TEST_ASSERT_EQ_INT(fake_usart3_dr_reads, 1U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
    TEST_ASSERT_EQ_INT(diag.raw_error_events, 0U);
    TEST_ASSERT_EQ_INT(diag.raw_ne_events, 0U);
    TEST_ASSERT_EQ_INT(diag.raw_fe_events, 0U);
    TEST_ASSERT_EQ_INT(diag.raw_ore_events, 0U);
    TEST_ASSERT_EQ_INT(diag.raw_pe_events, 0U);
    TEST_ASSERT_EQ_INT(diag.first_error.valid, 0);
}

static void test_each_raw_error_and_simultaneous_ne_fe(void)
{
    static const struct {
        uint32_t hal_bit;
        uint32_t sr_bit;
        uint32_t ne;
        uint32_t fe;
        uint32_t ore;
        uint32_t pe;
    } cases[] = {
        {HAL_UART_ERROR_NE, USART_SR_NE, 1U, 0U, 0U, 0U},
        {HAL_UART_ERROR_FE, USART_SR_FE, 0U, 1U, 0U, 0U},
        {HAL_UART_ERROR_ORE, USART_SR_ORE, 0U, 0U, 1U, 0U},
        {HAL_UART_ERROR_PE, USART_SR_PE, 0U, 0U, 0U, 1U},
        {HAL_UART_ERROR_NE | HAL_UART_ERROR_FE, USART_SR_NE | USART_SR_FE,
         1U, 1U, 0U, 0U}
    };

    for (uint8_t i = 0U; i < (uint8_t)(sizeof(cases) / sizeof(cases[0])); ++i) {
        BSP_Jy61_UartRuntimeDiag_t diag;
        BSP_Jy61_UartStats_t stats;

        fresh_diag();
        fake_usart3_inject_error(cases[i].hal_bit);
        TEST_ASSERT_EQ_INT(USART3->SR, cases[i].sr_bit);
        BSP_Jy61_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(fake_usart3_dr_reads_at_hal_entry, 0U);
        /* Error-only Fake event does not read DR or clear raw SR inside HAL. */
        TEST_ASSERT_EQ_INT(fake_usart3_dr_reads, 0U);
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
        TEST_ASSERT_EQ_INT(diag.raw_error_events, 1U);
        TEST_ASSERT_EQ_INT(diag.raw_ne_events, cases[i].ne);
        TEST_ASSERT_EQ_INT(diag.raw_fe_events, cases[i].fe);
        TEST_ASSERT_EQ_INT(diag.raw_ore_events, cases[i].ore);
        TEST_ASSERT_EQ_INT(diag.raw_pe_events, cases[i].pe);
        TEST_ASSERT_EQ_INT(diag.first_error.valid, 1);
        TEST_ASSERT_EQ_INT(diag.first_error.sr, cases[i].sr_bit);
        TEST_ASSERT_EQ_INT(diag.first_error.cr1, 0x0000200CU);
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
        TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
        TEST_ASSERT_EQ_INT(stats.ne_errors, cases[i].ne);
        TEST_ASSERT_EQ_INT(stats.fe_errors, cases[i].fe);
        TEST_ASSERT_EQ_INT(stats.ore_errors, cases[i].ore);
        TEST_ASSERT_EQ_INT(stats.pe_errors, cases[i].pe);
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
        TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
        TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);
        TEST_ASSERT_EQ_INT(stats.rx_received, 0U);
        TEST_ASSERT_EQ_INT(stats.rx_restart_failures, 0U);
    }
}

static void test_first_site_is_not_overwritten_and_counts_are_independent(void)
{
    BSP_Jy61_UartRuntimeDiag_t diag;
    BSP_Jy61_UartStats_t stats;
    uint32_t first_sr;

    fresh_diag();
    fake_usart3_regs.CR2 = 0x00002000U;
    fake_usart3_regs.CR3 = 0x00000400U;
    fake_gpiob_regs.IDR = 0x0000A5A5U;
    fake_usart3_inject_error(HAL_UART_ERROR_NE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
    TEST_ASSERT_EQ_INT(diag.first_error.valid, 1);
    first_sr = diag.first_error.sr;
    TEST_ASSERT_EQ_INT(first_sr, USART_SR_NE);
    TEST_ASSERT_EQ_INT(diag.first_error.cr2, 0x00002000U);
    TEST_ASSERT_EQ_INT(diag.first_error.cr3, 0x00000400U);
    TEST_ASSERT_EQ_INT(diag.first_error.gpiob_crh, 0x444444B4U);
    TEST_ASSERT_EQ_INT(diag.first_error.gpiob_idr, 0x0000A5A5U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);

    /* Change registers and inject a different error; only counters may change. */
    fake_usart3_regs.CR1 = 0x00000000U;
    fake_usart3_regs.CR2 = 0x00001000U;
    fake_usart3_regs.CR3 = 0x00000000U;
    fake_gpiob_regs.IDR = 0x00005A5AU;
    fake_usart3_inject_rx(0x51U);
    fake_usart3_inject_error(HAL_UART_ERROR_FE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_dr_reads_at_hal_entry, 1U);
    TEST_ASSERT_EQ_INT(fake_usart3_dr_reads, 2U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
    TEST_ASSERT_EQ_INT(diag.first_error.valid, 1);
    TEST_ASSERT_EQ_INT(diag.first_error.sr, first_sr);
    TEST_ASSERT_EQ_INT(diag.first_error.cr1, 0x0000200CU);
    TEST_ASSERT_EQ_INT(diag.first_error.cr2, 0x00002000U);
    TEST_ASSERT_EQ_INT(diag.first_error.cr3, 0x00000400U);
    TEST_ASSERT_EQ_INT(diag.first_error.gpiob_idr, 0x0000A5A5U);
    TEST_ASSERT_EQ_INT(diag.raw_error_events, 2U);
    TEST_ASSERT_EQ_INT(diag.raw_ne_events, 1U);
    TEST_ASSERT_EQ_INT(diag.raw_fe_events, 1U);
    TEST_ASSERT_EQ_INT(diag.raw_ore_events, 0U);
    TEST_ASSERT_EQ_INT(diag.raw_pe_events, 0U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 2U);
    TEST_ASSERT_EQ_INT(stats.ne_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.fe_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_received, 1U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.recoveries, 2U);
    TEST_ASSERT_EQ_INT(stats.recovery_failures, 0U);
    TEST_ASSERT_EQ_INT(stats.rx_restart_failures, 0U);
}

static void test_getter_never_reads_dr_or_clears_pending_flags(void)
{
    BSP_Jy61_UartRuntimeDiag_t diag;
    uint32_t sr_before;

    fresh_diag();
    fake_usart3_inject_rx(0x55U);
    fake_usart3_inject_error(HAL_UART_ERROR_NE | HAL_UART_ERROR_FE);
    sr_before = USART_SR_RXNE | USART_SR_NE | USART_SR_FE;
    TEST_ASSERT_EQ_INT(USART3->SR, sr_before);
    for (uint8_t i = 0U; i < 3U; ++i) {
        TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
        TEST_ASSERT_EQ_INT(USART3->SR, sr_before);
        TEST_ASSERT_EQ_INT(fake_usart3_dr_reads, 0U);
        TEST_ASSERT_EQ_INT(diag.raw_error_events, 0U);
        TEST_ASSERT_EQ_INT(diag.first_error.valid, 0U);
    }
    BSP_Jy61_Uart_IrqHandler();
    /* Before HAL entry no DR access happened; HAL's own read occurs once. */
    TEST_ASSERT_EQ_INT(fake_usart3_dr_reads_at_hal_entry, 0U);
    TEST_ASSERT_EQ_INT(fake_usart3_dr_reads, 1U);
    TEST_ASSERT_EQ_INT(BSP_Jy61_Uart_GetRuntimeDiag(&diag), ERR_OK);
    TEST_ASSERT_EQ_INT(diag.first_error.valid, 1);
    TEST_ASSERT_EQ_INT(diag.first_error.sr, sr_before);
    TEST_ASSERT_EQ_INT(diag.raw_error_events, 1U);
    TEST_ASSERT_EQ_INT(diag.raw_ne_events, 1U);
    TEST_ASSERT_EQ_INT(diag.raw_fe_events, 1U);
}

int main(void)
{
    test_config_captured_once_and_struct_is_coherent();
    test_normal_receive_does_not_count_raw_error();
    test_each_raw_error_and_simultaneous_ne_fe();
    test_first_site_is_not_overwritten_and_counts_are_independent();
    test_getter_never_reads_dr_or_clears_pending_flags();
    TEST_SUMMARY();
}
