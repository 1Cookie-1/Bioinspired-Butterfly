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

static void expect_pair(const char *values, const char *stats)
{
    size_t first = strlen(values);
    size_t total = first + strlen(stats);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, total);
    TEST_ASSERT(memcmp(fake_usart1_tx_captured, values, first) == 0);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[first], stats, strlen(stats)) == 0);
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

static void test_valid_data_and_all_required_fields(void)
{
    AttitudeSnapshot_t snapshot;

    fixture_reset();
    send_valid_triplet(1000U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(1000U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    Jy61Diag_Poll(1000U);
    drain_diag(1000U, strlen(VALID_VALUES)
                        + strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n"));
    expect_pair(VALID_VALUES,
                "IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");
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
    drain_diag(2000U, strlen("IMU Accel(g) X=+4.000 Y=-2.000 Z=+0.000 "
                             "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
                             "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n")
                        + strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n"));
    expect_pair("IMU Accel(g) X=+4.000 Y=-2.000 Z=+0.000 "
                "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
                "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n",
                "IMU Valid=0 Stale=1 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");
    clear_debug_capture();
}

static void test_stale_data_keeps_values_but_reports_invalid_stale(void)
{
    fixture_reset();
    send_valid_triplet(1000U);
    Jy61Diag_Poll(1000U);
    drain_diag(1000U, strlen(VALID_VALUES)
                        + strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n"));
    expect_pair(VALID_VALUES,
                "IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");
    clear_debug_capture();

    /* Age 251 ms exceeds the attitude timeout; stored values remain visible. */
    Jy61Diag_Poll(1251U);
    drain_diag(1251U, strlen(VALID_VALUES)
                        + strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n"));
    expect_pair(VALID_VALUES,
                "IMU Valid=0 Stale=1 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");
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
    drain_diag(103U, strlen("IMU Accel(g) X=+0.000 Y=+0.000 Z=+0.000 "
                            "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
                            "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n")
                        + strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n"));
    expect_pair("IMU Accel(g) X=+0.000 Y=+0.000 Z=+0.000 "
                "Gyro(dps) X=+0.00 Y=+0.00 Z=+0.00 "
                "Roll=+0.00 Pitch=+0.00 Yaw=+0.00\r\n",
                "IMU Valid=0 Stale=0 ChecksumErrors=1 UartErrors=1 Overflow=1\r\n");
    clear_debug_capture();
}

static void test_period_limit_and_time_wrap(void)
{
    const TimeMs_t start = 0xFFFFFF80U; /* +200 crosses uint32 wrap */
    const size_t pair = strlen(VALID_VALUES)
                        + strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");

    fixture_reset();
    send_valid_triplet(start);
    Jy61Diag_Poll(start); /* first call may emit immediately */
    drain_diag(start, pair);
    expect_pair(VALID_VALUES,
                "IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");
    clear_debug_capture();

    Jy61Diag_Poll(start + (JY61_DIAG_PERIOD_MS - 1U));
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);
    Jy61Diag_Poll(start + JY61_DIAG_PERIOD_MS); /* wrapped now */
    drain_diag(start + JY61_DIAG_PERIOD_MS, pair);
    TEST_ASSERT(fake_usart1_tx_captured_count == pair);
    expect_pair(VALID_VALUES,
                "IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");
    clear_debug_capture();

    Jy61Diag_Poll(start + (2U * JY61_DIAG_PERIOD_MS) - 1U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, 0);
    clear_debug_capture();
}

static void test_debug_queue_pressure_retries_whole_frames_without_waiting(void)
{
    const uint32_t raw_count = 32U;
    const size_t pair = strlen(VALID_VALUES)
                        + strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n");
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

    for (uint32_t i = 0U; i < 2000U && fake_usart1_tx_captured_count < raw_count + pair; ++i) {
        BSP_DebugUart_IrqHandler();
        BSP_DebugUart_Poll();
        Jy61Diag_Poll(3000U);
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, raw_count + pair);
    for (uint32_t i = 0U; i < raw_count; ++i) {
        TEST_ASSERT_EQ_INT(fake_usart1_tx_captured[i], (uint8_t)'Q');
    }
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[raw_count], VALID_VALUES,
                       strlen(VALID_VALUES)) == 0);
    TEST_ASSERT(memcmp(&fake_usart1_tx_captured[raw_count + strlen(VALID_VALUES)],
                       "IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n",
                       strlen("IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0\r\n")) == 0);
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
