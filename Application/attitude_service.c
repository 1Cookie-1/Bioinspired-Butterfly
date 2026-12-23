#include "attitude_service.h"
#include "bsp_jy61_uart.h"
#include "common_time.h"
#include <string.h>

static Jy61_Parser_t s_parser;
static float s_accel_g[3];
static float s_gyro_dps[3];
static float s_angle_deg[3];
static TimeMs_t s_group_time[3];
static uint8_t s_received_mask;
static uint32_t s_frame_count;
static uint32_t s_valid_samples;
static TimeMs_t s_last_update_ms;
static bool s_any_data;
static bool s_transport_ready;
static bool s_retry_started;
static TimeMs_t s_retry_start_ms;
static ErrorCode_e s_last_transport_error;
static BSP_Jy61_UartStats_t s_last_bsp_stats;
static uint32_t s_bytes_polled;

static void clear_freshness(void)
{
    s_received_mask = 0U;
    for (uint8_t i = 0U; i < 3U; ++i) { s_group_time[i] = 0U; }
}

static ErrorCode_e try_init(TimeMs_t now_ms)
{
    ErrorCode_e result = BSP_Jy61_Uart_Init();
    s_last_transport_error = result;
    if (result == ERR_OK) {
        s_transport_ready = true;
        (void)BSP_Jy61_Uart_GetStats(&s_last_bsp_stats);
    } else {
        s_transport_ready = false;
        s_retry_started = true;
        s_retry_start_ms = now_ms;
        clear_freshness();
    }
    return result;
}

ErrorCode_e AttitudeService_Init(void)
{
    (void)BSP_Jy61_Uart_Abort();
    memset(&s_parser, 0, sizeof(s_parser));
    memset(s_accel_g, 0, sizeof(s_accel_g));
    memset(s_gyro_dps, 0, sizeof(s_gyro_dps));
    memset(s_angle_deg, 0, sizeof(s_angle_deg));
    memset(s_group_time, 0, sizeof(s_group_time));
    memset(&s_last_bsp_stats, 0, sizeof(s_last_bsp_stats));
    s_received_mask = 0U;
    s_frame_count = 0U;
    s_valid_samples = 0U;
    s_last_update_ms = 0U;
    s_any_data = false;
    s_transport_ready = false;
    s_retry_started = false;
    s_retry_start_ms = 0U;
    s_last_transport_error = ERR_OK;
    s_bytes_polled = 0U;
    return try_init(0U);
}

static void commit_frame(const Jy61_Frame_t *frame, TimeMs_t now_ms)
{
    uint8_t group;

    switch (frame->kind) {
    case JY61_FRAME_ACCELERATION:
        for (uint8_t i = 0U; i < 3U; ++i) { s_accel_g[i] = frame->value[i]; }
        group = ATTITUDE_GROUP_ACCELERATION;
        break;
    case JY61_FRAME_ANGULAR_VELOCITY:
        for (uint8_t i = 0U; i < 3U; ++i) { s_gyro_dps[i] = frame->value[i]; }
        group = ATTITUDE_GROUP_GYROSCOPE;
        break;
    case JY61_FRAME_ANGLE:
        for (uint8_t i = 0U; i < 3U; ++i) { s_angle_deg[i] = frame->value[i]; }
        group = ATTITUDE_GROUP_ANGLE;
        break;
    default:
        return;
    }
    ++s_frame_count;
    s_last_update_ms = now_ms;
    s_any_data = true;
    s_group_time[(group == ATTITUDE_GROUP_ACCELERATION) ? 0U
                 : (group == ATTITUDE_GROUP_GYROSCOPE ? 1U : 2U)] = now_ms;
    if ((s_received_mask & group) == 0U) {
        s_received_mask = (uint8_t)(s_received_mask | group);
        if (s_received_mask == ATTITUDE_GROUP_ALL) { ++s_valid_samples; }
    }
}

static void note_bsp_state(const BSP_Jy61_UartStats_t *stats)
{
    if (stats->data_loss_epoch != s_last_bsp_stats.data_loss_epoch) {
        /* The epoch is an explicit stream break: never complete a cross-gap frame. */
        Jy61_Parser_DiscardPartial(&s_parser);
        clear_freshness();
    }
    s_last_bsp_stats = *stats;
}

static void expire_groups(TimeMs_t now_ms)
{
    if ((s_received_mask & ATTITUDE_GROUP_ACCELERATION) != 0U
        && Common_Time_ElapsedMs(now_ms, s_group_time[0]) > ATTITUDE_SERVICE_TIMEOUT_MS) {
        s_received_mask = (uint8_t)(s_received_mask & ~ATTITUDE_GROUP_ACCELERATION);
    }
    if ((s_received_mask & ATTITUDE_GROUP_GYROSCOPE) != 0U
        && Common_Time_ElapsedMs(now_ms, s_group_time[1]) > ATTITUDE_SERVICE_TIMEOUT_MS) {
        s_received_mask = (uint8_t)(s_received_mask & ~ATTITUDE_GROUP_GYROSCOPE);
    }
    if ((s_received_mask & ATTITUDE_GROUP_ANGLE) != 0U
        && Common_Time_ElapsedMs(now_ms, s_group_time[2]) > ATTITUDE_SERVICE_TIMEOUT_MS) {
        s_received_mask = (uint8_t)(s_received_mask & ~ATTITUDE_GROUP_ANGLE);
    }
}

ErrorCode_e AttitudeService_Poll(TimeMs_t now_ms)
{
    uint8_t byte;
    ErrorCode_e result;
    BSP_Jy61_UartStats_t bsp_stats;

    if (!s_transport_ready) {
        bool due = !s_retry_started
                   || Common_Time_ElapsedMs(now_ms, s_retry_start_ms)
                      >= ATTITUDE_SERVICE_RETRY_MS;
        if (!due) { return s_last_transport_error; }
        result = try_init(now_ms);
        if (result != ERR_OK) { return result; }
    }

    result = BSP_Jy61_Uart_Service();
    (void)BSP_Jy61_Uart_GetStats(&bsp_stats);
    note_bsp_state(&bsp_stats);
    if (result != ERR_OK) {
        s_last_transport_error = result;
        Jy61_Parser_DiscardPartial(&s_parser);
        clear_freshness();
        return result;
    }
    s_last_transport_error = ERR_OK;
    expire_groups(now_ms);

    for (uint32_t i = 0U; i < ATTITUDE_SERVICE_BYTE_BUDGET; ++i) {
        Jy61_Frame_t frame;
        result = BSP_Jy61_Uart_ReadByte(&byte);
        if (result == ERR_NOT_FOUND) { break; }
        if (result != ERR_OK) {
            s_last_transport_error = result;
            Jy61_Parser_DiscardPartial(&s_parser);
            clear_freshness();
            return result;
        }
        ++s_bytes_polled;
        if (Jy61_Parser_FeedByte(&s_parser, byte, &frame) == JY61_FEED_FRAME) {
            commit_frame(&frame, now_ms);
        }
    }
    /*
     * Catch a loss that arrived while draining. Stale bytes have already been
     * rejected by the BSP; reset any partial candidate formed before that ISR.
     */
    (void)BSP_Jy61_Uart_GetStats(&bsp_stats);
    note_bsp_state(&bsp_stats);
    return ERR_OK;
}

ErrorCode_e AttitudeService_GetSnapshot(TimeMs_t now_ms, AttitudeSnapshot_t *snapshot)
{
    uint8_t fresh = 0U;
    BSP_Jy61_UartStats_t bsp_stats;
    static const uint8_t groups[3] = {
        ATTITUDE_GROUP_ACCELERATION, ATTITUDE_GROUP_GYROSCOPE, ATTITUDE_GROUP_ANGLE
    };

    if (snapshot == NULL) { return ERR_NULL_PTR; }
    memset(snapshot, 0, sizeof(*snapshot));
    snapshot->timestamp_ms = s_last_update_ms;
    snapshot->frame_count = s_frame_count;
    snapshot->valid_samples = s_valid_samples;
    (void)BSP_Jy61_Uart_GetStats(&bsp_stats);
    if (bsp_stats.data_loss_epoch != s_last_bsp_stats.data_loss_epoch) {
        /* Loss observed by ISR but not yet consumed by Poll: do not appear fresh. */
        fresh = 0U;
    } else {
        for (uint8_t i = 0U; i < 3U; ++i) {
            if ((s_received_mask & groups[i]) != 0U
                && Common_Time_ElapsedMs(now_ms, s_group_time[i])
                   <= ATTITUDE_SERVICE_TIMEOUT_MS) {
                fresh = (uint8_t)(fresh | groups[i]);
            }
        }
    }
    snapshot->fresh_mask = fresh;
    snapshot->valid = fresh == ATTITUDE_GROUP_ALL;
    snapshot->stale = s_any_data && !snapshot->valid;
    for (uint8_t i = 0U; i < 3U; ++i) {
        snapshot->acceleration_g[i] = s_accel_g[i];
        snapshot->angular_velocity_dps[i] = s_gyro_dps[i];
    }
    snapshot->roll_deg = s_angle_deg[0];
    snapshot->pitch_deg = s_angle_deg[1];
    snapshot->yaw_deg = s_angle_deg[2];
    return ERR_OK;
}

ErrorCode_e AttitudeService_GetStats(AttitudeServiceStats_t *stats)
{
    const Jy61_ParserStats_t *parser_stats;
    BSP_Jy61_UartStats_t bsp_stats;

    if (stats == NULL) { return ERR_NULL_PTR; }
    memset(stats, 0, sizeof(*stats));
    parser_stats = Jy61_Parser_GetStats(&s_parser);
    if (parser_stats == NULL) { return ERR_INVALID_STATE; }
    (void)BSP_Jy61_Uart_GetStats(&bsp_stats);
    stats->bytes_polled = s_bytes_polled;
    stats->supported_frames = parser_stats->supported_frames;
    stats->unsupported_frames = parser_stats->unsupported_frames;
    stats->checksum_errors = parser_stats->checksum_errors;
    stats->noise_bytes = parser_stats->noise_bytes;
    stats->resyncs = parser_stats->resyncs;
    stats->uart_errors = bsp_stats.uart_errors;
    stats->fe_errors = bsp_stats.fe_errors;
    stats->ne_errors = bsp_stats.ne_errors;
    stats->ore_errors = bsp_stats.ore_errors;
    stats->pe_errors = bsp_stats.pe_errors;
    stats->rx_overflow_drops = bsp_stats.rx_overflow_drops;
    stats->data_loss_epoch = bsp_stats.data_loss_epoch;
    stats->rx_stale_discarded = bsp_stats.rx_stale_discarded;
    stats->rx_received = bsp_stats.rx_received;
    stats->rx_restart_failures = bsp_stats.rx_restart_failures;
    stats->recovery_attempts = bsp_stats.recovery_attempts;
    stats->recovery_failures = bsp_stats.recovery_failures;
    stats->recoveries = bsp_stats.recoveries;
    stats->init_failures = bsp_stats.init_failures;
    return ERR_OK;
}
