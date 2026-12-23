/*
 * Diagnostic line-buffer boundary test with a deliberately maximal snapshot
 * and all counters at UINT32_MAX. AttitudeService is stubbed only here so
 * those boundary values can be injected directly without billions of events.
 */
#include "test_framework.h"
#include "attitude_service.h"
#include "bsp_uart.h"
#include "jy61_diag.h"
#include "stm32f1xx_hal.h"
#include "usart.h"

static AttitudeSnapshot_t s_snapshot;
static AttitudeServiceStats_t s_stats;

ErrorCode_e AttitudeService_GetSnapshot(TimeMs_t now_ms, AttitudeSnapshot_t *snapshot)
{
    (void)now_ms;
    if (snapshot == NULL) { return ERR_NULL_PTR; }
    *snapshot = s_snapshot;
    return ERR_OK;
}

ErrorCode_e AttitudeService_GetStats(AttitudeServiceStats_t *stats)
{
    if (stats == NULL) { return ERR_NULL_PTR; }
    *stats = s_stats;
    return ERR_OK;
}

static const char MAX_VALUES[] =
    "IMU Accel(g) X=-16.000 Y=-16.000 Z=-16.000 "
    "Gyro(dps) X=-2000.00 Y=-2000.00 Z=-2000.00 "
    "Roll=-180.00 Pitch=-180.00 Yaw=-180.00\r\n";
static const char MAX_STATS[] =
    "IMU Valid=0 Stale=1 ChecksumErrors=4294967295 UartErrors=4294967295 Overflow=4294967295\r\n";
static const char MAX_CLASSES[] =
    "IMU Errors FE=4294967295 NE=4294967295 ORE=4294967295 PE=4294967295\r\n";
static const char MAX_RECOVERY[] =
    "IMU Recovery recoveries=4294967295 recovery_failures=4294967295 "
    "rx_received=4294967295 rx_restart_failures=4294967295\r\n";

int main(void)
{
    const char *lines[4] = {MAX_VALUES, MAX_STATS, MAX_CLASSES, MAX_RECOVERY};
    size_t expected = 0U;
    size_t offset = 0U;

    memset(&s_snapshot, 0, sizeof(s_snapshot));
    for (uint8_t i = 0U; i < 3U; ++i) {
        s_snapshot.acceleration_g[i] = -16.0f;
        s_snapshot.angular_velocity_dps[i] = -2000.0f;
    }
    s_snapshot.roll_deg = -180.0f;
    s_snapshot.pitch_deg = -180.0f;
    s_snapshot.yaw_deg = -180.0f;
    s_snapshot.valid = false;
    s_snapshot.stale = true;
    memset(&s_stats, 0xFF, sizeof(s_stats));

    for (uint8_t i = 0U; i < 4U; ++i) {
        TEST_ASSERT(strlen(lines[i]) <= BSP_DEBUG_UART_TX_CAPACITY);
        expected += strlen(lines[i]);
    }
    TEST_ASSERT_EQ_INT(strlen(MAX_VALUES), 126U);
    TEST_ASSERT_EQ_INT(strlen(MAX_STATS), 89U);
    TEST_ASSERT_EQ_INT(strlen(MAX_CLASSES), 69U);
    TEST_ASSERT_EQ_INT(strlen(MAX_RECOVERY), 119U);

    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    fake_uart1_reset_capture();
    Jy61Diag_Init();
    Jy61Diag_Poll(0U);
    for (uint32_t i = 0U; i < 5000U && fake_usart1_tx_captured_count < expected; ++i) {
        BSP_DebugUart_IrqHandler();
        BSP_DebugUart_Poll();
        Jy61Diag_Poll(0U);
    }
    TEST_ASSERT_EQ_INT(fake_usart1_tx_captured_count, expected);
    TEST_ASSERT_EQ_INT(expected, 403U);
    for (uint8_t i = 0U; i < 4U; ++i) {
        size_t length = strlen(lines[i]);
        TEST_ASSERT(memcmp(&fake_usart1_tx_captured[offset], lines[i], length) == 0);
        offset += length;
    }
    TEST_ASSERT_EQ_INT(huart1.gState, FAKE_UART_STATE_READY);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_GetDroppedCount(), 0U);
    TEST_SUMMARY();
}
