#include "jy61_diag.h"

#if JY61_DIAG_ENABLE

#include "attitude_service.h"
#include "bsp_jy61_uart.h"
#include "bsp_uart.h"
#include "common_time.h"
#include <stdbool.h>
#include <stdint.h>

#define DIAG_FRAME_CAPACITY BSP_DEBUG_UART_TX_CAPACITY
#define DIAG_MAX_FRAMES 8U
#define DIAG_RAW_PERIOD_MS 1000U

typedef struct {
    uint8_t *bytes;
    uint16_t length;
    bool overflow;
} DiagText_t;

static uint8_t s_pending[DIAG_MAX_FRAMES][DIAG_FRAME_CAPACITY];
static uint16_t s_pending_length[DIAG_MAX_FRAMES];
static uint8_t s_pending_index;
static uint8_t s_pending_count;
static bool s_has_sample;
static TimeMs_t s_last_capture_ms;
static bool s_config_emitted;
static bool s_first_raw_emitted;
static bool s_has_raw_sample;
static TimeMs_t s_last_raw_ms;

static void append_char(DiagText_t *text, char c)
{
    if (text->length >= DIAG_FRAME_CAPACITY) {
        text->overflow = true;
        return;
    }
    text->bytes[text->length++] = (uint8_t)c;
}

static void append_text(DiagText_t *text, const char *value)
{
    while (*value != '\0') {
        append_char(text, *value);
        ++value;
    }
}

static void append_unsigned(DiagText_t *text, uint32_t value)
{
    char digits[10];
    uint8_t count = 0U;

    do {
        digits[count++] = (char)('0' + (value % 10U));
        value /= 10U;
    } while (value != 0U);
    while (count > 0U) { append_char(text, digits[--count]); }
}

static void append_hex32(DiagText_t *text, uint32_t value)
{
    static const char digits[] = "0123456789ABCDEF";

    for (uint8_t remaining = 8U; remaining > 0U; --remaining) {
        append_char(text, digits[(value >> ((remaining - 1U) * 4U)) & 0x0FU]);
    }
}

static void append_fixed(DiagText_t *text, float value, int32_t factor)
{
    float scaled_float = value * (float)factor;
    int32_t scaled;
    uint32_t magnitude;
    int32_t divisor;
    uint32_t fraction;

    scaled = (int32_t)(scaled_float >= 0.0f
                       ? (scaled_float + 0.5f) : (scaled_float - 0.5f));
    if (scaled < 0) {
        append_char(text, '-');
        magnitude = (uint32_t)(-scaled);
    } else {
        append_char(text, '+');
        magnitude = (uint32_t)scaled;
    }
    append_unsigned(text, magnitude / (uint32_t)factor);
    append_char(text, '.');
    fraction = magnitude % (uint32_t)factor;
    for (divisor = factor / 10; divisor > 0; divisor /= 10) {
        append_char(text, (char)('0' + ((fraction / (uint32_t)divisor) % 10U)));
    }
}

static uint16_t finish_text(DiagText_t *text)
{
    append_char(text, '\r');
    append_char(text, '\n');
    return text->overflow ? 0U : text->length;
}

static void build_values_line(const AttitudeSnapshot_t *snapshot, uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU Accel(g) X=");
    append_fixed(&text, snapshot->acceleration_g[0], 1000);
    append_text(&text, " Y=");
    append_fixed(&text, snapshot->acceleration_g[1], 1000);
    append_text(&text, " Z=");
    append_fixed(&text, snapshot->acceleration_g[2], 1000);
    append_text(&text, " Gyro(dps) X=");
    append_fixed(&text, snapshot->angular_velocity_dps[0], 100);
    append_text(&text, " Y=");
    append_fixed(&text, snapshot->angular_velocity_dps[1], 100);
    append_text(&text, " Z=");
    append_fixed(&text, snapshot->angular_velocity_dps[2], 100);
    append_text(&text, " Roll=");
    append_fixed(&text, snapshot->roll_deg, 100);
    append_text(&text, " Pitch=");
    append_fixed(&text, snapshot->pitch_deg, 100);
    append_text(&text, " Yaw=");
    append_fixed(&text, snapshot->yaw_deg, 100);
    s_pending_length[frame] = finish_text(&text);
}

static void build_stats_line(const AttitudeSnapshot_t *snapshot,
                             const AttitudeServiceStats_t *stats, uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU Valid=");
    append_char(&text, snapshot->valid ? '1' : '0');
    append_text(&text, " Stale=");
    append_char(&text, snapshot->stale ? '1' : '0');
    append_text(&text, " ChecksumErrors=");
    append_unsigned(&text, stats->checksum_errors);
    append_text(&text, " UartErrors=");
    append_unsigned(&text, stats->uart_errors);
    append_text(&text, " Overflow=");
    append_unsigned(&text, stats->rx_overflow_drops);
    s_pending_length[frame] = finish_text(&text);
}

static void build_error_classes_line(const AttitudeServiceStats_t *stats, uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU Errors FE=");
    append_unsigned(&text, stats->fe_errors);
    append_text(&text, " NE=");
    append_unsigned(&text, stats->ne_errors);
    append_text(&text, " ORE=");
    append_unsigned(&text, stats->ore_errors);
    append_text(&text, " PE=");
    append_unsigned(&text, stats->pe_errors);
    s_pending_length[frame] = finish_text(&text);
}

static void build_recovery_line(const AttitudeServiceStats_t *stats, uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU Recovery recoveries=");
    append_unsigned(&text, stats->recoveries);
    append_text(&text, " recovery_failures=");
    append_unsigned(&text, stats->recovery_failures);
    append_text(&text, " rx_received=");
    append_unsigned(&text, stats->rx_received);
    append_text(&text, " rx_restart_failures=");
    append_unsigned(&text, stats->rx_restart_failures);
    s_pending_length[frame] = finish_text(&text);
}

static void build_config_line(const BSP_Jy61_UartConfigSnapshot_t *config, uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU CFG PCLK1=");
    append_unsigned(&text, config->pclk1_hz);
    append_text(&text, " BAUD=");
    append_unsigned(&text, config->baud_rate);
    append_text(&text, " WORD=");
    append_hex32(&text, config->word_length);
    append_text(&text, " STOP=");
    append_hex32(&text, config->stop_bits);
    append_text(&text, " PARITY=");
    append_hex32(&text, config->parity);
    append_text(&text, " MODE=");
    append_hex32(&text, config->mode);
    append_text(&text, " FLOW=");
    append_hex32(&text, config->hw_flow_ctl);
    append_text(&text, " OVER=");
    append_hex32(&text, config->over_sampling);
    s_pending_length[frame] = finish_text(&text);
}

static void build_config_registers_line(const BSP_Jy61_UartConfigSnapshot_t *config,
                                        uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU CFGREG BRR=");
    append_hex32(&text, config->brr);
    append_text(&text, " CR1=");
    append_hex32(&text, config->cr1);
    append_text(&text, " CR2=");
    append_hex32(&text, config->cr2);
    append_text(&text, " CR3=");
    append_hex32(&text, config->cr3);
    append_text(&text, " RCCCR=");
    append_hex32(&text, config->rcc_cr);
    append_text(&text, " RCCCFGR=");
    append_hex32(&text, config->rcc_cfgr);
    append_text(&text, " CRH=");
    append_hex32(&text, config->gpiob_crh);
    s_pending_length[frame] = finish_text(&text);
}

static void build_first_error_line(const BSP_Jy61_UartFirstErrorSnapshot_t *first,
                                   uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU RAW FIRST SR=");
    append_hex32(&text, first->sr);
    append_text(&text, " CR1=");
    append_hex32(&text, first->cr1);
    append_text(&text, " CR2=");
    append_hex32(&text, first->cr2);
    append_text(&text, " CR3=");
    append_hex32(&text, first->cr3);
    append_text(&text, " CRH=");
    append_hex32(&text, first->gpiob_crh);
    append_text(&text, " IDR=");
    append_hex32(&text, first->gpiob_idr);
    s_pending_length[frame] = finish_text(&text);
}

static void build_raw_error_counts_line(const BSP_Jy61_UartRuntimeDiag_t *runtime,
                                        uint8_t frame)
{
    DiagText_t text = {s_pending[frame], 0U, false};

    append_text(&text, "IMU RAW ERR EVENTS=");
    append_unsigned(&text, runtime->raw_error_events);
    append_text(&text, " NE=");
    append_unsigned(&text, runtime->raw_ne_events);
    append_text(&text, " FE=");
    append_unsigned(&text, runtime->raw_fe_events);
    append_text(&text, " ORE=");
    append_unsigned(&text, runtime->raw_ore_events);
    append_text(&text, " PE=");
    append_unsigned(&text, runtime->raw_pe_events);
    s_pending_length[frame] = finish_text(&text);
}

static void submit_one_pending(void)
{
    Bsp_Uart_TxTicket_t ticket;
    Bsp_Uart_TxResult_e result;

    if (s_pending_index >= s_pending_count) { return; }
    result = BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART1,
                                   s_pending[s_pending_index],
                                   s_pending_length[s_pending_index], &ticket);
    if (result == BSP_UART_TX_ACCEPTED || result == BSP_UART_TX_START_FAILED) {
        ++s_pending_index;
        if (s_pending_index >= s_pending_count) {
            s_pending_index = 0U;
            s_pending_count = 0U;
        }
    } else if (result != BSP_UART_TX_NO_SPACE) {
        /* Debug channel unavailable/error: abandon complete pending frames. */
        s_pending_index = 0U;
        s_pending_count = 0U;
    }
}

void Jy61Diag_Init(void)
{
    s_pending_index = 0U;
    s_pending_count = 0U;
    s_has_sample = false;
    s_last_capture_ms = 0U;
    s_config_emitted = false;
    s_first_raw_emitted = false;
    s_has_raw_sample = false;
    s_last_raw_ms = 0U;
}

void Jy61Diag_Poll(TimeMs_t now_ms)
{
    AttitudeSnapshot_t snapshot;
    AttitudeServiceStats_t stats;
    BSP_Jy61_UartRuntimeDiag_t runtime;
    uint8_t frame_count = 0U;
    bool config_emitted = s_config_emitted;
    bool first_raw_emitted = s_first_raw_emitted;
    bool raw_sampled = s_has_raw_sample;
    TimeMs_t raw_sample_ms = s_last_raw_ms;

    if (s_pending_index < s_pending_count) {
        /* Backpressure: finish the captured set before taking another sample. */
        submit_one_pending();
        return;
    }
    if (s_has_sample
        && Common_Time_ElapsedMs(now_ms, s_last_capture_ms) < JY61_DIAG_PERIOD_MS) {
        return;
    }
    s_has_sample = true;
    s_last_capture_ms = now_ms;
    if (AttitudeService_GetSnapshot(now_ms, &snapshot) != ERR_OK) { return; }
    if (AttitudeService_GetStats(&stats) != ERR_OK) { return; }
    if (BSP_Jy61_Uart_GetRuntimeDiag(&runtime) != ERR_OK) { return; }

    for (uint8_t i = 0U; i < DIAG_MAX_FRAMES; ++i) { s_pending_length[i] = 0U; }
    build_values_line(&snapshot, frame_count++);
    build_stats_line(&snapshot, &stats, frame_count++);
    build_error_classes_line(&stats, frame_count++);
    build_recovery_line(&stats, frame_count++);
    if (!config_emitted && runtime.config.valid) {
        build_config_line(&runtime.config, frame_count++);
        build_config_registers_line(&runtime.config, frame_count++);
        config_emitted = true;
    }
    if (!first_raw_emitted && runtime.first_error.valid) {
        build_first_error_line(&runtime.first_error, frame_count++);
        first_raw_emitted = true;
    }
    if (runtime.raw_error_events != 0U
        && (!raw_sampled
            || Common_Time_ElapsedMs(now_ms, raw_sample_ms) >= DIAG_RAW_PERIOD_MS)) {
        build_raw_error_counts_line(&runtime, frame_count++);
        raw_sampled = true;
        raw_sample_ms = now_ms;
    }
    for (uint8_t i = 0U; i < frame_count; ++i) {
        if (s_pending_length[i] == 0U) { return; }
    }
    s_config_emitted = config_emitted;
    s_first_raw_emitted = first_raw_emitted;
    s_has_raw_sample = raw_sampled;
    s_last_raw_ms = raw_sample_ms;
    s_pending_index = 0U;
    s_pending_count = frame_count;
    submit_one_pending();
}

#else

void Jy61Diag_Init(void) { }
void Jy61Diag_Poll(TimeMs_t now_ms) { (void)now_ms; }

#endif /* JY61_DIAG_ENABLE */
