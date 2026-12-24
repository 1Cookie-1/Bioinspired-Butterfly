/**
 * @file    wing_control.h
 * @brief   First-version nonblocking fixed-preset flapping supervisor.
 *
 * All target writes go through ServoControl and therefore its production
 * safety gate. This module never touches HAL, GPIO, TIM registers or CCRs.
 * With the default Config/wing_config.h "not configured" values, START is
 * rejected and no target or output is changed.
 */
#ifndef WING_CONTROL_H
#define WING_CONTROL_H

#include "common_types.h"
#include "error_code.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WING_CONTROL_OFF = 0,
    WING_CONTROL_START_PENDING,
    WING_CONTROL_RUNNING,
    WING_CONTROL_FAULTED
} Wing_Control_State_e;

/** Reset supervisor state only; does not access servo/PWM. */
void WingControl_Init(void);

/**
 * Request the one fixed preset after ServoControl safety admission.
 * Returns ERR_OK when already RUNNING (idempotent, phase not reset),
 * ERR_BUSY for first start awaiting natural updates or duplicate while
 * START_PENDING, ERR_NOT_SUPPORTED for unconfigured preset/safety-disabled
 * targets, and latches other execution failures. No PWM registers are
 * accessed directly; targets/start use public ServoControl APIs.
 */
ErrorCode_e WingControl_Start(void);

/**
 * Cancel the flapping task only. Clears pending/running/timing state so later
 * Poll calls cannot write targets. Does not stop servo outputs: STOP/S and
 * fault handlers call the existing ServoControl stop paths separately.
 * Latched faults are not cleared by STOP.
 */
void WingControl_Stop(void);

/**
 * Main-loop only. Advances nonblocking start when both channels become
 * RUNNING with no ServoControl pending mask, then updates both preloaded
 * targets at fixed elapsed-time ticks. Returns latching error or ERR_OK;
 * waiting for a pending start is healthy and returns ERR_OK. Never loops on
 * time/HAL flags and never waits for TX or TIM updates.
 */
ErrorCode_e WingControl_Poll(TimeMs_t now_ms);

Wing_Control_State_e WingControl_GetState(void);
ErrorCode_e WingControl_GetFault(void);

#ifdef __cplusplus
}
#endif

#endif /* WING_CONTROL_H */
