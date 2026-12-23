/**
 * @file    attitude_service.h
 * @brief   Main-loop JY61P data service: bounded UART consumption, parser commit,
 *          freshness/timeout tracking and read-only application snapshots.
 */
#ifndef ATTITUDE_SERVICE_H
#define ATTITUDE_SERVICE_H

#include "common_types.h"
#include "error_code.h"
#include "jy61_protocol.h"

#ifdef __cplusplus
extern "C" {
#endif

#define ATTITUDE_SERVICE_BYTE_BUDGET 32U
#define ATTITUDE_SERVICE_TIMEOUT_MS 250U
#define ATTITUDE_SERVICE_RETRY_MS 1000U

/* Group mask bits: all three are required for a valid aggregated attitude. */
#define ATTITUDE_GROUP_ACCELERATION 0x01U
#define ATTITUDE_GROUP_GYROSCOPE    0x02U
#define ATTITUDE_GROUP_ANGLE        0x04U
#define ATTITUDE_GROUP_ALL (ATTITUDE_GROUP_ACCELERATION \
                          | ATTITUDE_GROUP_GYROSCOPE | ATTITUDE_GROUP_ANGLE)

typedef struct {
    float acceleration_g[3];
    float angular_velocity_dps[3];
    float roll_deg;
    float pitch_deg;
    float yaw_deg;
    TimeMs_t timestamp_ms;    /* last checksum-valid supported frame, any group */
    uint32_t frame_count;     /* accepted supported frames since service init */
    uint32_t valid_samples;   /* times all groups became fresh since init/last fault */
    uint8_t fresh_mask;       /* groups received and within timeout at snapshot time */
    bool valid;               /* fresh_mask == ATTITUDE_GROUP_ALL */
    bool stale;               /* some data seen, but not all groups currently fresh */
} AttitudeSnapshot_t;

typedef struct {
    uint32_t bytes_polled;
    uint32_t supported_frames;
    uint32_t unsupported_frames;
    uint32_t checksum_errors;
    uint32_t noise_bytes;
    uint32_t resyncs;
    uint32_t uart_errors;
    uint32_t fe_errors;
    uint32_t ne_errors;
    uint32_t ore_errors;
    uint32_t pe_errors;
    uint32_t rx_overflow_drops;
    uint32_t data_loss_epoch;
    uint32_t rx_stale_discarded;
    uint32_t rx_received;
    uint32_t rx_restart_failures;
    uint32_t recovery_attempts;
    uint32_t recovery_failures;
    uint32_t recoveries;
    uint32_t init_failures;
} AttitudeServiceStats_t;

/** Reset service/parser, initialize dedicated USART3. Failure is recoverable via Poll. */
ErrorCode_e AttitudeService_Init(void);

/**
 * Main-loop only. Retries failed USART3 init at ATTITUDE_SERVICE_RETRY_MS, services
 * RX error recovery, then consumes at most ATTITUDE_SERVICE_BYTE_BUDGET bytes.
 * Never touches UART1/2 or Servo; caller decides how to handle a returned error.
 */
ErrorCode_e AttitudeService_Poll(TimeMs_t now_ms);

/**
 * Copy latest data and evaluate group freshness against the supplied monotonic
 * millisecond time. Timed-out data remains inspectable but valid is false/stale true.
 */
ErrorCode_e AttitudeService_GetSnapshot(TimeMs_t now_ms, AttitudeSnapshot_t *snapshot);

/** Combined parser and dedicated RX diagnostics. */
ErrorCode_e AttitudeService_GetStats(AttitudeServiceStats_t *stats);

#ifdef __cplusplus
}
#endif

#endif /* ATTITUDE_SERVICE_H */
