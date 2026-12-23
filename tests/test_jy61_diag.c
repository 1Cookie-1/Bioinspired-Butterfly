#include "test_framework.h"
#include "jy61_diag.h"
#include "attitude_service.h"
#include "bsp_jy61_uart.h"
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <string.h>

#if JY61_DIAG_ENABLE

static void make_frame(uint8_t type, const int16_t values[3], uint8_t out[11])
{
    uint8_t sum = 0U;
    out[0] = 0x55U;
    out[1] = type;
    for (uint8_t i = 0U; i < 3U; ++i) {
        out[2U + (2U * i)] = (uint8_t)((uint16_t)values[i] & 0xFFU);
        out[3U + (2U * i)] = (uint8_t)((uint16_t)values[i] >> 8U);
    }
    out[8] = 0U;
    out[9] = 0U;
    for (uint8_t i = 0U; i < 10U; ++i) { sum = (uint8_t)(sum + out[i]); }
    out[10] = sum;
}

static void send_frame(uint8_t type, const int16_t values[3])
{
    uint8_t frame[11];
    make_frame(type, values, frame);
    for (uint8_t i = 0U; i < 11U; ++i) {
        fake_usart3_inject_rx(frame[i]);
        BSP_Jy61_Uart_IrqHandler();
    }
}

static void fixture_reset(void)
{
    (void)BSP_Jy61_Uart_Abort();
    fake_usart3_reset_rx_state();
    TEST_ASSERT_EQ_INT(AttitudeService_Init(), ERR_OK);
    Jy61Diag_Init();
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
}

static void drain_diag(TimeMs_t now_ms, size_t expected)
{
    for (uint32_t i = 0U; i < 2000U && fake_usart1_tx_captured_count < expected; ++i) {
        BSP_DebugUart_IrqHandler();
        BSP_DebugUart_Poll();
        Jy61Diag_Poll(now_ms);
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, expected);
    TEST_ASSERT_EQ_INT(huart1.gState, FAKE_UART_STATE_READY);
}

static size_t diag_size(const char *values, const char *stats,
                        const char *errors, const char *recovery)
{
    return strlen(values) + strlen(stats) + strlen(errors) + strlen(recovery);
}

static void expect_four(const char *values, const char *stats,
                        const char *errors, const char *recovery)
{
    size_t offset = strlen(values);
    size_t total = diag_size(values, stats, errors, recovery);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, total);
    TEST_ASSERT(memcmp(fake_usart1_tx_captured, values, offset) == 0);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], stats, strlen(stats)) == 0);
    offset += strlen(stats);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], errors, strlen(errors)) == 0);
    offset += strlen(errors);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], recovery, strlen(recovery)) == 0);
}

static void expect_with_extra(const char *values, const char *stats,
                             const char *errors, const char *recovery,
                             const char *extra)
{
    size_t offset = strlen(values);
    size_t total = diag_size(values, stats, errors, recovery) + strlen(extra);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, total);
    TEST_ASSERT(memcmp(fake_usart1_tx_captured, values, offset) == 0);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], stats, strlen(stats)) == 0);
    offset += strlen(stats);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], errors, strlen(errors)) == 0);
    offset += strlen(errors);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], recovery, strlen(recovery)) == 0);
    offset += strlen(recovery);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], extra, strlen(extra)) == 0);
}

static void clear_debug_capture(void)
{
    fake_uart1_reset_capture();
}

static void send_valid_triplet(TimeMs_t now_ms)
{
    int16_t accel[3] = {16384, -16384, 8192};       /* 8, -8, 4 g */
    int16_t gyro[3] = {4096, -4096, 2048};           /* 250, -250, 125 deg/s */
    int16_t angle[3] = {8192, -4096, 16384};          /* 45, -22.5, 90 deg */
    send_frame(0x51U, accel);
    send_frame(0x52U, gyro);
    send_frame(0x53U, angle);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(now_ms), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(now_ms), ERR_OK);
}

static const char VALID_VALUES[] =
    "IMU Accel(g) X=+8.000 Y=-8.000 Z=+4.000 "
    "Gyro(dps) X=+250.00 Y=-250.00 Z=+125.00 "
    "Roll=+45.00 Pitch=-22.50 Yaw=+90.00\r\n";

static const char ZERO_CLASSES[] =
    "IMU Errors FE=0 NE=0 ORE=0 PE=0\r\n";

static const char VALID_RECOVERY[] =
    "IMU Recovery recoveries=0 recovery_failures=0 rx_received=33 rx_restart_failures=0\r\n";

static const char VALID_STATS[] =
    "IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n";

static const char CFG_LINES[] =
    "IMU CFG PCLK1=36000000 BAUD=9600 WORD=00000000 STOP=00000000 "
    "PARITY=00000000 MODE=0000000C FLOW=00000000 OVER=00000000\r\n"
    "IMU CFGREG BRR=00000EA6 CR1=0000200C CR2=00000000 CR3=00000000 "
    "RCCCR=03030083 RCCCFGR=0000001A CRH=444444B4\r\n";

static const char RAW_FIRST_ORE[] =
    "IMU RAW FIRST SR=00000008 CR1=0000200C CR2=00000000 CR3=00000000 "
    "CRH=444444B4 IDR=0000FFFF\r\n"
    "IMU RAW ERR EVENTS=1 NE=0 FE=0 ORE=1 PE=0\r\n";

static const char RAW_FIRST_COMBINED[] =
    "IMU RAW FIRST SR=0000002F CR1=0000200C CR2=00000000 CR3=00000000 "
    "CRH=444444B4 IDR=0000FFFF\r\n"
    "IMU RAW ERR EVENTS=2 NE=2 FE=1 ORE=1 PE=1\r\n";

static void test_valid_data_and_all_required_fields(void)
{
    AttitudeSnapshot_t snapshot;

    fixture_reset();
    send_valid_triplet(1000U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(1000U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    Jy61Diag_Poll(1000U);
    drain_diag(1000U, diag_size(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY)
                     + strlen(CFG_LINES));
    expect_with_extra(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY, CFG_LINES);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, 0);
    TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 0);
    clear_debug_capture();
}

static void test_invalid_incomplete_data_is_reported_not_valid(void)
{
    int16_t accel[3] = {8192, -4096, 0}; /* only acceleration arrives */

    fixture_reset();
    send_frame(0x51U, accel);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(2000U), ERR_OK);
    Jy61Diag_Poll(2000U);
    {
        static const char values[] =
            "IMU Accel(g) X=+4.000 Y=-2.000 Z=+0.000 "
            "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
            "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n";
        static const char stats[] =
            "IMU Valid=0 Stale=1 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n";
        static const char recovery[] =
            "IMU Recovery recoveries=0 recovery_failures=0 rx_received=11 rx_restart_failures=0\r\n";
        drain_diag(2000U, diag_size(values, stats, ZERO_CLASSES, recovery)
                         + strlen(CFG_LINES));
        expect_with_extra(values, stats, ZERO_CLASSES, recovery, CFG_LINES);
    }
    clear_debug_capture();
}

static void test_stale_data_keeps_values_but_reports_invalid_stale(void)
{
    fixture_reset();
    send_valid_triplet(1000U);
    Jy61Diag_Poll(1000U);
    drain_diag(1000U, diag_size(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY)
                     + strlen(CFG_LINES));
    expect_with_extra(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY, CFG_LINES);
    clear_debug_capture();

    /* Age 251 ms exceeds the attitude timeout; stored values remain visible. */
    Jy61Diag_Poll(1251U);
    drain_diag(1251U, diag_size(VALID_VALUES,
                                "IMU Valid=0 Stale=1 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n",
                                ZERO_CLASSES, VALID_RECOVERY));
    expect_four(VALID_VALUES,
                "IMU Valid=0 Stale=1 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n",
                ZERO_CLASSES, VALID_RECOVERY);
    clear_debug_capture();
}

static void test_error_statistics_checksum_uart_and_overflow(void)
{
    int16_t values[3] = {1, 2, 3};
    uint8_t bad[11];

    fixture_reset();
    make_frame(0x51U, values, bad);
    bad[10] ^= 0x01U;
    for (uint8_t i = 0U; i < sizeof(bad); ++i) {
        fake_usart3_inject_rx(bad[i]);
        BSP_Jy61_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(100U), ERR_OK);

    fake_usart3_inject_error(HAL_UART_ERROR_ORE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(101U), ERR_OK);

    for (uint32_t i = 0U; i < BSP_JY61_UART_RX_RING_SIZE; ++i) {
        fake_usart3_inject_rx(0x11U);
        BSP_Jy61_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(102U), ERR_OK);
    {
        AttitudeServiceStats_t stats;
        TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
        TEST_ASSERT_EQ_INT(stats.checksum_errors, 1U);
        TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
        TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U);
    }
    Jy61Diag_Poll(103U);
    {
        static const char values[] =
            "IMU Accel(g) X=+0.000 Y=+0.000 Z=+0.000 "
            "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
            "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n";
        static const char stats[] =
            "IMU Valid=0 Stale=0 ChecksumErrors=1 UartErrors=1 Overflow=1\r\n";
        static const char errors[] =
            "IMU Errors FE=0 NE=0 ORE=1 PE=0\r\n";
        static const char recovery[] =
            "IMU Recovery recoveries=1 recovery_failures=0 rx_received=139 rx_restart_failures=0\r\n";
        drain_diag(103U, diag_size(values, stats, errors, recovery)
                         + strlen(CFG_LINES) + strlen(RAW_FIRST_ORE));
        expect_with_extra(values, stats, errors, recovery,
                          "IMU CFG PCLK1=36000000 BAUD=9600 WORD=00000000 STOP=00000000 "
                          "PARITY=00000000 MODE=0000000C FLOW=00000000 OVER=00000000\r\n"
                          "IMU CFGREG BRR=00000EA6 CR1=0000200C CR2=00000000 CR3=00000000 "
                          "RCCCR=03030083 RCCCFGR=0000001A CRH=444444B4\r\n"
                          "IMU RAW FIRST SR=00000008 CR1=0000200C CR2=00000000 CR3=00000000 "
                          "CRH=444444B4 IDR=0000FFFF\r\n"
                          "IMU RAW ERR EVENTS=1 NE=0 FE=0 ORE=1 PE=0\r\n");
    }
    clear_debug_capture();
}

static void test_combined_callback_classes_recovery_and_io_error_output(void)
{
    fixture_reset();
    fake_usart3_inject_rx(0xA5U); /* real HAL sets ErrorCode before calling RxCplt */
    fake_usart3_inject_error(HAL_UART_ERROR_FE | HAL_UART_ERROR_NE
                             | HAL_UART_ERROR_ORE | HAL_UART_ERROR_PE);
    BSP_Jy61_Uart_IrqHandler();
    /* Make the first recovery fail to rearm, then let the next Poll recover. */
    fake_usart3_receive_fail_remaining = 1;
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(4000U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(4000U), ERR_OK);
    /* A second callback with NE set twice in total. */
    fake_usart3_inject_error(HAL_UART_ERROR_NE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(4000U), ERR_OK);
    {
        static const char values[] =
            "IMU Accel(g) X=+0.000 Y=+0.000 Z=+0.000 "
            "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
            "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n";
        static const char stats[] =
            "IMU Valid=0 Stale=0 ChecksumErrors=0 UartErrors=2 Overflow=0\r\n";
        static const char errors[] =
            "IMU Errors FE=1 NE=2 ORE=1 PE=1\r\n";
        static const char recovery[] =
            "IMU Recovery recoveries=2 recovery_failures=1 rx_received=1 rx_restart_failures=0\r\n";
        AttitudeServiceStats_t service_stats;
        TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&service_stats), ERR_OK);
        TEST_ASSERT_EQ_INT(service_stats.uart_errors, 2U);
        TEST_ASSERT_EQ_INT(service_stats.fe_errors, 1U);
        TEST_ASSERT_EQ_INT(service_stats.ne_errors, 2U);
        TEST_ASSERT_EQ_INT(service_stats.ore_errors, 1U);
        TEST_ASSERT_EQ_INT(service_stats.pe_errors, 1U);
        TEST_ASSERT_EQ_INT(service_stats.recovery_attempts, 3U);
        TEST_ASSERT_EQ_INT(service_stats.recovery_failures, 1U);
        TEST_ASSERT_EQ_INT(service_stats.recoveries, 2U);
        TEST_ASSERT_EQ_INT(service_stats.rx_received, 1U);
        TEST_ASSERT_EQ_INT(service_stats.rx_restart_failures, 0U);
        Jy61Diag_Poll(4000U);
        drain_diag(4000U, diag_size(values, stats, errors, recovery)
                         + strlen(CFG_LINES) + strlen(RAW_FIRST_COMBINED));
        expect_with_extra(values, stats, errors, recovery,
                          "IMU CFG PCLK1=36000000 BAUD=9600 WORD=00000000 STOP=00000000 "
                          "PARITY=00000000 MODE=0000000C FLOW=00000000 OVER=00000000\r\n"
                          "IMU CFGREG BRR=00000EA6 CR1=0000200C CR2=00000000 CR3=00000000 "
                          "RCCCR=03030083 RCCCFGR=0000001A CRH=444444B4\r\n"
                          "IMU RAW FIRST SR=0000002F CR1=0000200C CR2=00000000 CR3=00000000 "
                          "CRH=444444B4 IDR=0000FFFF\r\n"
                          "IMU RAW ERR EVENTS=2 NE=2 FE=1 ORE=1 PE=1\r\n");
    }
    clear_debug_capture();
}

static void test_first_raw_once_and_raw_counts_low_frequency(void)
{
    static const char zero_values[] =
        "IMU Accel(g) X=+0.000 Y=+0.000 Z=+0.000 "
        "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
        "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n";
    static const char first_ne_rx[] =
        "IMU RAW FIRST SR=00000024 CR1=0000200C CR2=00000000 CR3=00000000 "
        "CRH=444444B4 IDR=0000FFFF\r\n"
        "IMU RAW ERR EVENTS=1 NE=1 FE=0 ORE=0 PE=0\r\n";
    static const char stats1[] =
        "IMU Valid=0 Stale=0 ChecksumErrors=0 UartErrors=1 Overflow=0\r\n";
    static const char errors1[] = "IMU Errors FE=0 NE=1 ORE=0 PE=0\r\n";
    static const char recovery1[] =
        "IMU Recovery recoveries=1 recovery_failures=0 rx_received=1 rx_restart_failures=0\r\n";
    static const char stats2[] =
        "IMU Valid=0 Stale=0 ChecksumErrors=0 UartErrors=2 Overflow=0\r\n";
    static const char errors2[] = "IMU Errors FE=1 NE=1 ORE=0 PE=0\r\n";
    static const char recovery2[] =
        "IMU Recovery recoveries=2 recovery_failures=0 rx_received=2 rx_restart_failures=0\r\n";
    static const char raw_counts2[] =
        "IMU RAW ERR EVENTS=2 NE=1 FE=1 ORE=0 PE=0\r\n";

    fixture_reset();
    fake_usart3_inject_rx(0x55U);
    fake_usart3_inject_error(HAL_UART_ERROR_NE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(1000U), ERR_OK);
    Jy61Diag_Poll(1000U);
    drain_diag(1000U, diag_size(zero_values, stats1, errors1, recovery1)
                     + strlen(CFG_LINES) + strlen(first_ne_rx));
    expect_with_extra(zero_values, stats1, errors1, recovery1,
                      "IMU CFG PCLK1=36000000 BAUD=9600 WORD=00000000 STOP=00000000 "
                      "PARITY=00000000 MODE=0000000C FLOW=00000000 OVER=00000000\r\n"
                      "IMU CFGREG BRR=00000EA6 CR1=0000200C CR2=00000000 CR3=00000000 "
                      "RCCCR=03030083 RCCCFGR=0000001A CRH=444444B4\r\n"
                      "IMU RAW FIRST SR=00000024 CR1=0000200C CR2=00000000 CR3=00000000 "
                      "CRH=444444B4 IDR=0000FFFF\r\n"
                      "IMU RAW ERR EVENTS=1 NE=1 FE=0 ORE=0 PE=0\r\n");
    clear_debug_capture();

    fake_usart3_inject_rx(0x52U);
    fake_usart3_inject_error(HAL_UART_ERROR_FE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(1250U), ERR_OK);
    Jy61Diag_Poll(1250U);
    drain_diag(1250U, diag_size(zero_values, stats2, errors2, recovery2));
    expect_four(zero_values, stats2, errors2, recovery2); /* no first/cfg replay */
    clear_debug_capture();

    Jy61Diag_Poll(2000U);
    drain_diag(2000U, diag_size(zero_values, stats2, errors2, recovery2)
                     + strlen(raw_counts2));
    expect_with_extra(zero_values, stats2, errors2, recovery2, raw_counts2);
    clear_debug_capture();
}

static void test_period_limit_and_time_wrap(void)
{
    const TimeMs_t start = 0xFFFFFF80U; /* +200 crosses uint32 wrap */
    const size_t pair = diag_size(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY);
    const size_t first_pair = pair + strlen(CFG_LINES);

    fixture_reset();
    send_valid_triplet(start);
    Jy61Diag_Poll(start); /* first call may emit immediately */
    drain_diag(start, first_pair);
    expect_with_extra(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY, CFG_LINES);
    clear_debug_capture();

    Jy61Diag_Poll(start + (JY61_DIAG_PERIOD_MS - 1U));
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);
    Jy61Diag_Poll(start + JY61_DIAG_PERIOD_MS); /* wrapped now */
    drain_diag(start + JY61_DIAG_PERIOD_MS, pair);
    TEST_ASSERT(fake_usart1_tx_captured_count == pair);
    expect_four(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY);
    clear_debug_capture();

    Jy61Diag_Poll(start + (2U * JY61_DIAG_PERIOD_MS) - 1U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);
    clear_debug_capture();
}

static void test_debug_queue_pressure_retries_whole_frames_without_waiting(void)
{
    const uint32_t raw_count = 32U;
    const size_t pair = diag_size(VALID_VALUES, VALID_STATS, ZERO_CLASSES, VALID_RECOVERY);
    const size_t first_pair = pair + strlen(CFG_LINES);
    int starts_before;

    fixture_reset();
    send_valid_triplet(3000U);
    for (uint32_t i = 0U; i < raw_count; ++i) { BSP_DebugUart_WriteByte((uint8_t)'Q'); }
    starts_before = fake_usart1_tx_start_calls;
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);

    /* Existing mirror data leaves too little room for the complete value line. */
    Jy61Diag_Poll(3000U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, starts_before);

    for (uint32_t i = 0U;
         i < 2000U && fake_usart1_tx_captured_count < raw_count + first_pair; ++i) {
        BSP_DebugUart_IrqHandler();
        BSP_DebugUart_Poll();
        Jy61Diag_Poll(3000U);
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, raw_count + first_pair);
    for (uint32_t i = 0U; i < raw_count; ++i) {
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[i], (uint8_t)'Q');
    }
    {
        size_t offset = raw_count;
        TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], VALID_VALUES,
                           strlen(VALID_VALUES)) == 0);
        offset += strlen(VALID_VALUES);
        TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], VALID_STATS,
                           strlen(VALID_STATS)) == 0);
        offset += strlen(VALID_STATS);
        TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], ZERO_CLASSES,
                           strlen(ZERO_CLASSES)) == 0);
        offset += strlen(ZERO_CLASSES);
        TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], VALID_RECOVERY,
                           strlen(VALID_RECOVERY)) == 0);
        offset += strlen(VALID_RECOVERY);
        TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], CFG_LINES,
                           strlen(CFG_LINES)) == 0);
    }
    clear_debug_capture();
}

int main(void)
{
    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    clear_debug_capture();
    TEST_ASSERT(JY61_DIAG_PERIOD_MS >= 100U && JY61_DIAG_PERIOD_MS <= 200U);
    test_valid_data_and_all_required_fields();
    test_invalid_incomplete_data_is_reported_not_valid();
    test_stale_data_keeps_values_but_reports_invalid_stale();
    test_error_statistics_checksum_uart_and_overflow();
    test_combined_callback_classes_recovery_and_io_error_output();
    test_first_raw_once_and_raw_counts_low_frequency();
    test_period_limit_and_time_wrap();
    test_debug_queue_pressure_retries_whole_frames_without_waiting();
    TEST_SUMMARY();
}

#else

int main(void)
{
    static const int16_t zero[3] = {0, 0, 0};
    uint8_t frame[11];
    int tx_starts;

    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Init(), ERR_OK);
    for (uint8_t type = 0x51U; type <= 0x53U; ++type) {
        uint8_t sum = 0U;
        memset(frame, 0, sizeof(frame));
        frame[0] = 0x55U;
        frame[1] = type;
        for (uint8_t i = 0U; i < 10U; ++i) { sum = (uint8_t)(sum + frame[i]); }
        (void)zero;
        frame[10] = sum;
        for (uint8_t i = 0U; i < sizeof(frame); ++i) {
            fake_usart3_inject_rx(frame[i]);
            BSP_Jy61_Uart_IrqHandler();
        }
    }
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(1000U), ERR_OK);
    {
        AttitudeSnapshot_t snapshot;
        TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(1000U, &snapshot), ERR_OK);
        TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    }
    fake_uart1_reset_capture();
    tx_starts = fake_usart1_tx_start_calls;
    Jy61Diag_Init();
    for (TimeMs_t now = 0U; now <= 2000U; now += 50U) { Jy61Diag_Poll(now); }
    Jy61Diag_Poll(1000U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, tx_starts);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    TEST_SUMMARY();
}

#endif
