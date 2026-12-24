/*
 * Compile-time guard for an explicitly enabled, non-default restricted wing
 * trial. Added only when WING_RESTRICTED_TRIAL_BUILD=ON with all eight
 * validated numeric inputs supplied by the builder. No runtime code here.
 * No endpoint, period, phase or safety value is supplied by this file.
 */
#include "hardware_config.h"
#include "servo_safety_config.h"
#include "wing_config.h"

#if !defined(WING_RESTRICTED_TRIAL_BUILD) || (WING_RESTRICTED_TRIAL_BUILD != 1U)
#error "wing_trial_guard.c is reserved for the explicit restricted trial build."
#endif

#if defined(SERVO_CENTER_LAB_BUILD) && (SERVO_CENTER_LAB_BUILD != 0U)
#error "Restricted wing trial must not be combined with the 1500 us center lab build."
#endif

_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U,
               "Restricted trial requires the validated shared safety window enabled.");
_Static_assert(SERVO_SAFETY_MIN_PULSE_US > 0U
               && SERVO_SAFETY_MIN_PULSE_US <= SERVO_SAFETY_MAX_PULSE_US
               && SERVO_SAFETY_MAX_PULSE_US <= HW_PWM_TIM_PERIOD,
               "Restricted trial safety window is not a valid timer-bounded range.");
_Static_assert(WING_PRESET_CONFIGURED == 1U,
               "Restricted trial must explicitly enable the fixed wing preset.");
_Static_assert(WING_PRESET_UPDATE_MS == 20U,
               "Restricted trial keeps the first-version 20 ms target update cadence.");

_Static_assert(WING_PRESET_LEFT_MIN_US >= SERVO_SAFETY_MIN_PULSE_US
               && WING_PRESET_LEFT_MAX_US <= SERVO_SAFETY_MAX_PULSE_US
               && WING_PRESET_RIGHT_MIN_US >= SERVO_SAFETY_MIN_PULSE_US
               && WING_PRESET_RIGHT_MAX_US <= SERVO_SAFETY_MAX_PULSE_US,
               "Every wing endpoint must lie inside the validated shared safety window.");
_Static_assert(HW_PWM_TIM_PERIOD == 3002U
               && HW_PWM_TIM_PRESCALER == 71U
               && HW_PWM_TIM_CLOCK_HZ == 72000000U
               && HW_PWM_TIM_TICK_US == 1U,
               "Restricted trial must preserve the nominal 333 Hz TIM3 tick setup.");
