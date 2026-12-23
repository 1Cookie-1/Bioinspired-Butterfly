#include "test_framework.h"
#include "attitude_service.h"
#include "bsp_jy61_uart.h"
#include "bsp_uart.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <math.h>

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

static void fresh(void)
{
    (void)BSP_Jy61_Uart_Abort();
    fake_uart_reset();
    TEST_ASSERT_EQ_INT(AttitudeService_Init(), ERR_OK);
}

static bool near(float a, float b)
{
    return fabsf(a - b) < 0.001f;
}

static void test_commit_partial_frames_then_valid_and_timeout(void)
{
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t accel[3] = {16384, -16384, 32767};
    int16_t gyro[3] = {-32768, 32767, 16384};
    int16_t angle[3] = {8192, -8192, -32768};
    const TimeMs_t t = 1000U;

    fresh();
    send_frame(0x51U, accel);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(t), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(t, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, ATTITUDE_GROUP_ACCELERATION);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, t);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 1U);
    TEST_ASSERT_EQ_INT(snapshot.valid_samples, 0U);
    TEST_ASSERT(near(snapshot.acceleration_g[0], 8.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[1], -8.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[0], 0.0f));

    send_frame(0x52U, gyro);
    send_frame(0x53U, angle);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(t), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(t, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.stale, 0);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, ATTITUDE_GROUP_ALL);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);
    TEST_ASSERT_EQ_INT(snapshot.valid_samples, 1U);
    TEST_ASSERT(near(snapshot.angular_velocity_dps[0], -2000.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[2], 1000.0f));
    TEST_ASSERT(near(snapshot.roll_deg, 45.0f));
    TEST_ASSERT(near(snapshot.pitch_deg, -45.0f));
    TEST_ASSERT(near(snapshot.yaw_deg, -180.0f));

    /* Inclusive boundary is fresh; one millisecond later data is retained but stale. */
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(t + ATTITUDE_SERVICE_TIMEOUT_MS, &snapshot),
                       ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(t + ATTITUDE_SERVICE_TIMEOUT_MS + 1U, &snapshot),
                       ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, 0);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, t);
    TEST_ASSERT(near(snapshot.yaw_deg, -180.0f)); /* last values not misreported valid */

    /* Only fresh observations of all three groups restore validity. */
    send_frame(0x51U, accel);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(t + 300U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(t + 300U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, ATTITUDE_GROUP_ACCELERATION);
    send_frame(0x52U, gyro);
    send_frame(0x53U, angle);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(t + 300U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(t + 300U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, t + 300U);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 6U);
    TEST_ASSERT_EQ_INT(snapshot.valid_samples, 2U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.bytes_polled, 66U);
    TEST_ASSERT_EQ_INT(stats.supported_frames, 6U);
    TEST_ASSERT_EQ_INT(stats.checksum_errors, 0U);
}

static void test_wrap_timeout_and_invalid_frames_do_not_update(void)
{
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t values[3] = {100, -100, 200};
    uint8_t bad[11], unsupported[11];
    const TimeMs_t start = 0xFFFFFFF0U;

    fresh();
    send_frame(0x51U, values);
    send_frame(0x52U, values);
    send_frame(0x53U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(start), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(start), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(start + 250U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, start);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(start + 251U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);

    fresh();
    send_frame(0x51U, values);
    send_frame(0x52U, values);
    send_frame(0x53U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(100U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(100U), ERR_OK);
    make_frame(0x53U, values, bad);
    bad[10] ^= 0x01U;
    for (uint8_t i = 0U; i < 11U; ++i) {
        fake_usart3_inject_rx(bad[i]);
        BSP_Jy61_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(150U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(150U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1); /* bad frame did not destroy last valid sample */
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, 100U); /* nor refresh its age */
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.checksum_errors, 1U);

    make_frame(0x54U, values, unsupported);
    for (uint8_t i = 0U; i < 11U; ++i) {
        fake_usart3_inject_rx(unsupported[i]);
        BSP_Jy61_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(200U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(200U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, 100U);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.unsupported_frames, 1U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(351U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(100U, NULL), ERR_NULL_PTR);
}

static void test_bounded_poll_and_receive_overflow_invalidates(void)
{
    static const uint8_t noise[44] = {0};
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t values[3] = {1, -1, 2};

    fresh();
    for (uint32_t i = 0U; i < sizeof(noise); ++i) {
        fake_usart3_inject_rx(noise[i]);
        BSP_Jy61_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(10U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.bytes_polled, ATTITUDE_SERVICE_BYTE_BUDGET);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(10U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.bytes_polled, sizeof(noise));
    TEST_ASSERT_EQ_INT(stats.noise_bytes, sizeof(noise));

    fresh();
    send_frame(0x51U, values);
    send_frame(0x52U, values);
    send_frame(0x53U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(500U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(500U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(500U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    /* Fill the transport while main is busy: one byte is dropped, not overwritten. */
    for (uint32_t i = 0U; i < BSP_JY61_UART_RX_RING_SIZE; ++i) {
        fake_usart3_inject_rx((uint8_t)0x11U);
        BSP_Jy61_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(510U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 0U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(510U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, 0);
    /* Drain all queued noise within bounded polls; receiver remains usable. */
    for (uint32_t i = 0U; i < 5U; ++i) {
        TEST_ASSERT_EQ_INT(AttitudeService_Poll(520U), ERR_OK);
    }
    send_frame(0x51U, values);
    send_frame(0x52U, values);
    send_frame(0x53U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(600U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(600U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(600U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.stale, 0);
}

static void test_uart_error_recovery_invalidates_then_new_frames_restore(void)
{
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t values[3] = {1, -1, 2};

    fresh();
    send_frame(0x51U, values);
    send_frame(0x52U, values);
    send_frame(0x53U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(100U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(100U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(100U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);

    fake_usart3_inject_error(HAL_UART_ERROR_ORE);
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 0);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(120U), ERR_OK); /* main-loop recovery */
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 1U);
    TEST_ASSERT_EQ_INT(stats.recoveries, 1U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(120U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, 0);
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 1);

    send_frame(0x51U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(130U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(130U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0); /* one group is not enough after fault */
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, ATTITUDE_GROUP_ACCELERATION);
    send_frame(0x52U, values);
    send_frame(0x53U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(140U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(140U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.stale, 0);
}

static void test_init_failure_retries_without_global_fault(void)
{
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t values[3] = {3, 4, 5};

    (void)BSP_Jy61_Uart_Abort();
    fake_uart_reset();
    /* Fake HAL returns non-READY; BSP rejects it without entering HAL receive. */
    fake_usart3_init_result = HAL_ERROR;
    TEST_ASSERT_EQ_INT(AttitudeService_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.init_failures, 1U);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 0);
    fake_usart3_init_result = HAL_OK;
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(0U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(999U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 1);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart3_mx_init_calls, 2);
    TEST_ASSERT_EQ_INT(fake_usart3_nvic_enabled, 1);
    send_frame(0x51U, values);
    send_frame(0x52U, values);
    send_frame(0x53U, values);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(1000U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.init_failures, 1U);
}

static void test_usart1_usart2_untouched_by_sensor_traffic(void)
{
    AttitudeSnapshot_t snapshot;
    int16_t values[3] = {1, 2, 3};
    uint8_t got;

    (void)BSP_Jy61_Uart_Abort();
    (void)BSP_Uart_Abort();
    fake_uart_reset();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    {
        int usart2_rx_irq_before = fake_uart_rx_callback_calls;
        int usart2_err_before = fake_uart_error_callback_calls;
        int usart1_irq_before = fake_usart1_tx_irq_calls;
        uint32_t usart2_nvic_enable_before = (uint32_t)fake_uart_nvic_enable_calls;
        int usart1_tx_start_before = fake_usart1_tx_start_calls;
        TEST_ASSERT_EQ_INT(AttitudeService_Init(), ERR_OK);
        send_frame(0x51U, values);
        send_frame(0x52U, values);
        send_frame(0x53U, values);
        TEST_ASSERT_EQ_INT(AttitudeService_Poll(1U), ERR_OK);
        TEST_ASSERT_EQ_INT(AttitudeService_Poll(1U), ERR_OK);
        TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(1U, &snapshot), ERR_OK);
        TEST_ASSERT_EQ_INT(snapshot.valid, 1);
        fake_usart3_inject_error(HAL_UART_ERROR_ORE);
        BSP_Jy61_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(AttitudeService_Poll(2U), ERR_OK);
        send_frame(0x51U, values);
        TEST_ASSERT_EQ_INT(AttitudeService_Poll(3U), ERR_OK);
        TEST_ASSERT_EQ_INT(fake_uart_rx_callback_calls, usart2_rx_irq_before);
        TEST_ASSERT_EQ_INT(fake_uart_error_callback_calls, usart2_err_before);
        TEST_ASSERT_EQ_INT(fake_usart1_tx_irq_calls, usart1_irq_before);
        TEST_ASSERT_EQ_INT(fake_uart_nvic_enable_calls, usart2_nvic_enable_before);
        TEST_ASSERT_EQ_INT(fake_usart1_tx_start_calls, usart1_tx_start_before);
        TEST_ASSERT_EQ_INT(fake_uart_receive_armed, 1);
        TEST_ASSERT_EQ_INT(fake_uart_nvic_enabled, 1);
        TEST_ASSERT_EQ_INT(fake_usart1_nvic_enabled, 1);
        TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
        TEST_ASSERT_EQ_INT(BSP_DebugUart_GetError(), ERR_OK);
        TEST_ASSERT_EQ_INT(BSP_Uart_ReadByte(&got), ERR_NOT_FOUND);
        TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    }
}

static void inject_bytes(const uint8_t *bytes, size_t count)
{
    for (size_t i = 0U; i < count; ++i) {
        fake_usart3_inject_rx(bytes[i]);
        BSP_Jy61_Uart_IrqHandler();
    }
}

static int s_attitude_refill_calls;
static int s_attitude_hook_skip;

static void attitude_adversarial_refill(void)
{
    const uint32_t budget = BSP_JY61_UART_READ_MAX_STALE_DISCARDS;

    if (s_attitude_hook_skip > 0) {
        --s_attitude_hook_skip;
        return;
    }
    if (s_attitude_refill_calls >= (int)budget) { return; }
    ++s_attitude_refill_calls;
    fake_usart3_inject_rx((uint8_t)0x80U);
    BSP_Jy61_Uart_IrqHandler();
    fake_usart3_inject_rx((uint8_t)0x81U);
    BSP_Jy61_Uart_IrqHandler();
}

static void test_stale_budget_keeps_poll_bounded_and_resumes_to_valid_data(void)
{
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t accel[3] = {4096, -4096, 0};
    int16_t gyro[3] = {2048, 0, -2048};
    int16_t angle[3] = {8192, -4096, 16384};
    const uint32_t budget = BSP_JY61_UART_READ_MAX_STALE_DISCARDS;

    fresh();
    for (uint32_t i = 0U; i < (BSP_JY61_UART_RX_RING_SIZE - 1U); ++i) {
        fake_usart3_inject_rx((uint8_t)i);
        BSP_Jy61_Uart_IrqHandler();
    }
    fake_usart3_inject_rx(0xEEU);
    BSP_Jy61_Uart_IrqHandler();

    s_attitude_refill_calls = 0;
    s_attitude_hook_skip = 1; /* first guarded exit is Poll's initial GetStats */
    fake_irq_on_unmask = attitude_adversarial_refill;
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(10U), ERR_OK);
    fake_irq_on_unmask = NULL;
    TEST_ASSERT_EQ_INT(s_attitude_refill_calls, budget);
    TEST_ASSERT_EQ_INT(fake_irq_masked, 0);
    TEST_ASSERT_EQ_INT(fake_irq_disable_calls, fake_irq_restore_calls);
    TEST_ASSERT_EQ_INT(fake_usart3_hal_calls_while_masked, 0);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, budget);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U + budget);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U + budget);
    TEST_ASSERT_EQ_INT(stats.uart_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.bytes_polled, 0U);
    TEST_ASSERT_EQ_INT(stats.supported_frames, 0U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(10U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, 0);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 0U);

    /* No new loss now: next Poll continues old-byte cleanup from saved tail. */
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(11U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, 2U * budget);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U + budget);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U + budget);
    TEST_ASSERT_EQ_INT(stats.bytes_polled, 0U);
    TEST_ASSERT_EQ_INT(stats.checksum_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.noise_bytes, 0U);

    /* Queue empty; a full legal post-break attitude parses in FIFO order. */
    send_frame(0x51U, accel);
    send_frame(0x52U, gyro);
    send_frame(0x53U, angle);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(20U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(20U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(20U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.stale, 0);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);
    TEST_ASSERT(near(snapshot.acceleration_g[0], 2.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[1], -2.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[0], 125.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[2], -125.0f));
    TEST_ASSERT(near(snapshot.roll_deg, 45.0f));
    TEST_ASSERT(near(snapshot.pitch_deg, -22.5f));
    TEST_ASSERT(near(snapshot.yaw_deg, 90.0f));
}

static void test_partial_frame_overflow_cannot_bridge_into_valid_frame(void)
{
    static const uint8_t partial[2] = {0x55U, 0x51U};
    /* Valid 0x53 frame: angle=45,-45,90 deg. Its first 9 bytes also complete
     * the abandoned [55 51] prefix as a checksum-valid acceleration frame. */
    static const uint8_t angle_break_vector[11] = {
        0x55U, 0x53U, 0x00U, 0x20U, 0x00U, 0xE0U,
        0x00U, 0x40U, 0x8EU, 0x00U, 0x76U
    };
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t accel[3] = {16384, -16384, 8192};       /* 8,-8,4 g */
    int16_t gyro[3] = {4096, -4096, 0};             /* 250,-250,0 deg/s */
    int16_t zero[3] = {0, 0, 0};
    int16_t fresh_accel[3] = {-16384, 16384, -8192}; /* -8,8,-4 g */
    int16_t fresh_gyro[3] = {-2048, 2048, 1024};      /* -125,125,62.5 */

    fresh();
    send_frame(0x51U, accel);
    send_frame(0x52U, gyro);
    send_frame(0x53U, zero);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(10U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(10U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(10U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);

    /* Parser now holds a genuine incomplete [header,type] candidate. */
    inject_bytes(partial, sizeof(partial));
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(20U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(20U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);

    /* Busy main: 127 queued bytes, ending in another header/type prefix. */
    for (uint32_t i = 0U; i < (BSP_JY61_UART_RX_RING_SIZE - 3U); ++i) {
        fake_usart3_inject_rx(0x00U);
        BSP_Jy61_Uart_IrqHandler();
    }
    inject_bytes(&partial[0], 1U);
    inject_bytes(&partial[1], 1U);
    fake_usart3_inject_rx(0xEEU); /* 128th byte overflows: explicit stream break */
    BSP_Jy61_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(fake_usart3_receive_armed, 1);

    /* Snapshot notices an ISR-published loss even before the next Poll. */
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(25U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, 0);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, 10U);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);

    /* Poll handles the epoch change: reset partial candidate and drop old epoch. */
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(30U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 1U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 1U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, BSP_JY61_UART_RX_RING_SIZE - 1U);
    TEST_ASSERT_EQ_INT(stats.checksum_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.noise_bytes, 0U);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(30U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, 0);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);
    TEST_ASSERT(near(snapshot.acceleration_g[0], 8.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[1], -8.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[2], 4.0f));

    /* One complete legal post-break angle frame must be parsed normally. */
    inject_bytes(angle_break_vector, sizeof(angle_break_vector));
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(40U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(40U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 4U);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, 40U);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, ATTITUDE_GROUP_ANGLE);
    TEST_ASSERT_EQ_INT(snapshot.stale, 1);
    TEST_ASSERT(near(snapshot.roll_deg, 45.0f));
    TEST_ASSERT(near(snapshot.pitch_deg, -45.0f));
    TEST_ASSERT(near(snapshot.yaw_deg, 90.0f));
    /* The abandoned acceleration prefix must NOT have consumed this frame. */
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 4U); /* no bogus extra accel frame */
    TEST_ASSERT(near(snapshot.acceleration_g[0], 8.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[1], -8.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[2], 4.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[0], 250.0f));

    /* New valid acceleration/gyro complete a fresh, correct attitude sample. */
    send_frame(0x51U, fresh_accel);
    send_frame(0x52U, fresh_gyro);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(50U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(50U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.stale, 0);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, ATTITUDE_GROUP_ALL);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, 50U);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 6U);
    TEST_ASSERT(near(snapshot.acceleration_g[0], -8.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[1], 8.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[2], -4.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[0], -125.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[1], 125.0f));
}

static void test_multiple_overflows_reset_each_break_and_recover(void)
{
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    int16_t accel[3] = {4096, 0, -4096};
    int16_t gyro[3] = {0, 2048, 0};
    int16_t angle[3] = {8192, -4096, 16384};

    fresh();
    for (uint32_t i = 0U; i < (BSP_JY61_UART_RX_RING_SIZE - 1U); ++i) {
        fake_usart3_inject_rx((uint8_t)i);
        BSP_Jy61_Uart_IrqHandler();
    }
    for (uint32_t i = 1U; i <= 5U; ++i) {
        fake_usart3_inject_rx((uint8_t)(0xA0U + i));
        BSP_Jy61_Uart_IrqHandler();
    }
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(10U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 0);
    TEST_ASSERT_EQ_INT(snapshot.fresh_mask, 0);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(10U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.rx_overflow_drops, 5U);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 5U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, BSP_JY61_UART_RX_RING_SIZE - 1U);
    TEST_ASSERT_EQ_INT(stats.checksum_errors, 0U);
    TEST_ASSERT_EQ_INT(stats.noise_bytes, 0U);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 0U);

    send_frame(0x51U, accel);
    send_frame(0x52U, gyro);
    send_frame(0x53U, angle);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(20U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_Poll(20U), ERR_OK);
    TEST_ASSERT_EQ_INT(AttitudeService_GetSnapshot(20U, &snapshot), ERR_OK);
    TEST_ASSERT_EQ_INT(snapshot.valid, 1);
    TEST_ASSERT_EQ_INT(snapshot.stale, 0);
    TEST_ASSERT_EQ_INT(snapshot.frame_count, 3U);
    TEST_ASSERT_EQ_INT(snapshot.timestamp_ms, 20U);
    TEST_ASSERT(near(snapshot.acceleration_g[0], 2.0f));
    TEST_ASSERT(near(snapshot.acceleration_g[2], -2.0f));
    TEST_ASSERT(near(snapshot.angular_velocity_dps[1], 125.0f));
    TEST_ASSERT(near(snapshot.roll_deg, 45.0f));
    TEST_ASSERT(near(snapshot.pitch_deg, -22.5f));
    TEST_ASSERT(near(snapshot.yaw_deg, 90.0f));
    TEST_ASSERT_EQ_INT(AttitudeService_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.data_loss_epoch, 5U);
    TEST_ASSERT_EQ_INT(stats.rx_stale_discarded, BSP_JY61_UART_RX_RING_SIZE - 1U);
}

int main(void)
{
    test_commit_partial_frames_then_valid_and_timeout();
    test_wrap_timeout_and_invalid_frames_do_not_update();
    test_bounded_poll_and_receive_overflow_invalidates();
    test_uart_error_recovery_invalidates_then_new_frames_restore();
    test_init_failure_retries_without_global_fault();
    test_partial_frame_overflow_cannot_bridge_into_valid_frame();
    test_multiple_overflows_reset_each_break_and_recover();
    test_stale_budget_keeps_poll_bounded_and_resumes_to_valid_data();
    test_usart1_usart2_untouched_by_sensor_traffic();
    TEST_SUMMARY();
}
