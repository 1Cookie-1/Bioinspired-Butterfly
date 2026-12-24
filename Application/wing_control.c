#include "wing_control.h"
#include "wing_config.h"
#include "servo.h"
#include "servo_control.h"
#if WING_PRESET_CONFIGURED
#include "hardware_config.h"
#endif

/*
 * Synthetic host-test values are supplied by test target compile definitions
 * only. Production defaults are configured=0 and zero timing/pulse sentinels.
 */
#if WING_PRESET_CONFIGURED
_Static_assert(WING_PRESET_PERIOD_MS >= 2U, "Preset period must be positive.");
_Static_assert(WING_PRESET_UPDATE_MS >= 20U,
               "First-version wing target updates keep the 20 ms minimum interval.");
_Static_assert(WING_PRESET_PERIOD_MS >= (2U * WING_PRESET_UPDATE_MS),
               "Preset needs at least two target updates per period.");
_Static_assert(WING_PRESET_RIGHT_PHASE_MS < WING_PRESET_PERIOD_MS,
               "Right phase offset must fall inside one period.");
_Static_assert(WING_PRESET_LEFT_MIN_US > 0U
               && WING_PRESET_LEFT_MIN_US < WING_PRESET_LEFT_MAX_US
               && WING_PRESET_LEFT_MAX_US <= HW_PWM_TIM_PERIOD,
               "Left preset endpoints must be an ordered timer-window range.");
_Static_assert(WING_PRESET_RIGHT_MIN_US > 0U
               && WING_PRESET_RIGHT_MIN_US < WING_PRESET_RIGHT_MAX_US
               && WING_PRESET_RIGHT_MAX_US <= HW_PWM_TIM_PERIOD,
               "Right preset endpoints must be an ordered timer-window range.");
#endif

static Wing_Control_State_e s_state;
static ErrorCode_e s_fault;
static TimeMs_t s_start_ms;
static TimeMs_t s_last_update_ms;

#if WING_PRESET_CONFIGURED
static ErrorCode_e latch_failure(ErrorCode_e reason)
{
    if (reason == ERR_OK) { reason = ERR_UNKNOWN; }
    s_fault = reason;
    s_state = WING_CONTROL_FAULTED;
    return reason;
}

static bool ctl_status(Servo_Id_e id, Servo_Control_Status_t *status)
{
    return ServoControl_GetChannelStatus(id, status) == ERR_OK;
}

static ErrorCode_e fail_if_servo_fault(void)
{
    ErrorCode_e fault = ServoControl_GetFault();
    if (fault != ERR_OK) { return latch_failure(fault); }
    return ERR_OK;
}

#if WING_PRESET_CONFIGURED
static uint32_t preset_pulse(uint32_t low, uint32_t high,
                             uint32_t phase_ms, uint32_t period_ms)
{
    uint32_t delta = high - low;
    uint32_t half = period_ms / 2U;

    if (phase_ms < half) {
        return low + ((delta * phase_ms) / half);
    }
    return low + ((delta * (period_ms - phase_ms)) / (period_ms - half));
}

static void preset_targets(TimeMs_t now_ms, uint32_t *left, uint32_t *right)
{
    uint32_t elapsed = (uint32_t)(now_ms - s_start_ms);
    uint32_t left_phase = elapsed % WING_PRESET_PERIOD_MS;
    uint32_t right_phase = (left_phase + WING_PRESET_RIGHT_PHASE_MS)
                           % WING_PRESET_PERIOD_MS;

    *left = preset_pulse(WING_PRESET_LEFT_MIN_US, WING_PRESET_LEFT_MAX_US,
                         left_phase, WING_PRESET_PERIOD_MS);
    *right = preset_pulse(WING_PRESET_RIGHT_MIN_US, WING_PRESET_RIGHT_MAX_US,
                          right_phase, WING_PRESET_PERIOD_MS);
}

static void targets_at_start(uint32_t *left, uint32_t *right)
{
    *left = preset_pulse(WING_PRESET_LEFT_MIN_US, WING_PRESET_LEFT_MAX_US,
                         0U, WING_PRESET_PERIOD_MS);
    *right = preset_pulse(WING_PRESET_RIGHT_MIN_US, WING_PRESET_RIGHT_MAX_US,
                          WING_PRESET_RIGHT_PHASE_MS, WING_PRESET_PERIOD_MS);
}
#endif

/*
 * Request start for any OFF channel. A previously registered pending batch is
 * left alone. This only calls ServoControl_Start, never sets a new target.
 */
static ErrorCode_e request_missing_starts(void)
{
    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        Servo_Id_e id = (Servo_Id_e)i;
        Servo_Control_Status_t status;
        ErrorCode_e result;

        if (!ctl_status(id, &status)) { return latch_failure(ERR_UNKNOWN); }
        if (status.state == SERVO_CONTROL_RUNNING) { continue; }
        if (ServoControl_GetPendingMask() != 0U) { return ERR_BUSY; }
        result = ServoControl_Start(id);
        if (result == ERR_OK) { continue; }
        if (result == ERR_BUSY) {
            if (ServoControl_GetPendingMask() != 0U) { return ERR_BUSY; }
            return ERR_BUSY;
        }
        return latch_failure(result);
    }
    return fail_if_servo_fault();
}
#endif

void WingControl_Init(void)
{
    s_state = WING_CONTROL_OFF;
    s_fault = ERR_OK;
    s_start_ms = 0U;
    s_last_update_ms = 0U;
}

void WingControl_Stop(void)
{
    s_start_ms = 0U;
    s_last_update_ms = 0U;
    if (s_state != WING_CONTROL_FAULTED) { s_state = WING_CONTROL_OFF; }
}

ErrorCode_e WingControl_GetFault(void)
{
    return s_fault;
}

Wing_Control_State_e WingControl_GetState(void)
{
    return s_state;
}

ErrorCode_e WingControl_Start(void)
{
#if !WING_PRESET_CONFIGURED
    return ERR_NOT_SUPPORTED;
#else
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    uint32_t left_target;
    uint32_t right_target;
    ErrorCode_e result;

    if (s_fault != ERR_OK) { return s_fault; }
    if (s_state == WING_CONTROL_RUNNING) { return ERR_OK; }
    if (s_state == WING_CONTROL_START_PENDING) { return ERR_BUSY; }
    if (s_state != WING_CONTROL_OFF) { return latch_failure(ERR_INVALID_STATE); }
    result = fail_if_servo_fault();
    if (result != ERR_OK) { return result; }
    if (ServoControl_GetPendingMask() != 0U) { return ERR_BUSY; }
    if (!ctl_status(SERVO_ID_LEFT, &left) || !ctl_status(SERVO_ID_RIGHT, &right)) {
        return latch_failure(ERR_UNKNOWN);
    }
    /* Never hijack manual L/R/B targets or an already active channel. */
    if (left.state != SERVO_CONTROL_OFF || right.state != SERVO_CONTROL_OFF) {
        return ERR_BUSY;
    }

    targets_at_start(&left_target, &right_target);
    result = ServoControl_SetTarget(SERVO_ID_LEFT, left_target);
    if (result != ERR_OK) { (void)ServoControl_StopAll(); return result; }
    result = ServoControl_SetTarget(SERVO_ID_RIGHT, right_target);
    if (result != ERR_OK) { (void)ServoControl_StopAll(); return result; }

    s_state = WING_CONTROL_START_PENDING;
    s_start_ms = 0U;
    s_last_update_ms = 0U;
    result = request_missing_starts();
    if (result == ERR_BUSY || result == ERR_OK) { return ERR_BUSY; }
    if (s_state != WING_CONTROL_FAULTED) {
        s_state = WING_CONTROL_OFF;
        if (ServoControl_GetPendingMask() == 0U) { (void)ServoControl_StopAll(); }
        return result;
    }
    return result;
#endif
}

ErrorCode_e WingControl_Poll(TimeMs_t now_ms)
{
#if !WING_PRESET_CONFIGURED
    (void)now_ms;
    return s_fault;
#else
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    ErrorCode_e result;

    if (s_fault != ERR_OK) { return s_fault; }
    if (s_state == WING_CONTROL_OFF) { return ERR_OK; }
    result = fail_if_servo_fault();
    if (result != ERR_OK) { return result; }
    if (!ctl_status(SERVO_ID_LEFT, &left) || !ctl_status(SERVO_ID_RIGHT, &right)) {
        return latch_failure(ERR_UNKNOWN);
    }

    if (s_state == WING_CONTROL_START_PENDING) {
        result = request_missing_starts();
        if (result == ERR_BUSY) { return ERR_OK; }
        if (result != ERR_OK) { return result; }
        if (!ctl_status(SERVO_ID_LEFT, &left)
            || !ctl_status(SERVO_ID_RIGHT, &right)) {
            return latch_failure(ERR_UNKNOWN);
        }
        if (ServoControl_GetPendingMask() != 0U
            || left.state != SERVO_CONTROL_RUNNING
            || right.state != SERVO_CONTROL_RUNNING) {
            return ERR_OK; /* still waiting, deliberately no target update */
        }
        s_start_ms = now_ms;
        s_last_update_ms = now_ms;
        s_state = WING_CONTROL_RUNNING;
        return ERR_OK;
    }

    if (s_state != WING_CONTROL_RUNNING) { return ERR_INVALID_STATE; }
    if (ServoControl_GetPendingMask() != 0U
        || left.state != SERVO_CONTROL_RUNNING
        || right.state != SERVO_CONTROL_RUNNING) {
        return latch_failure(ERR_INVALID_STATE);
    }
    if ((uint32_t)(now_ms - s_last_update_ms) < WING_PRESET_UPDATE_MS) {
        return ERR_OK;
    }

    {
        uint32_t left_target;
        uint32_t right_target;
        preset_targets(now_ms, &left_target, &right_target);
        result = ServoControl_SetTarget(SERVO_ID_LEFT, left_target);
        if (result != ERR_OK) { return latch_failure(result); }
        result = ServoControl_SetTarget(SERVO_ID_RIGHT, right_target);
        if (result != ERR_OK) { return latch_failure(result); }
    }
    s_last_update_ms = now_ms;
    return ERR_OK;
#endif
}
