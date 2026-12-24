/*
 * Compile-time guard for the non-production 1500 us midpoint bench build.
 * This translation unit is added only when SERVO_CENTER_LAB_BUILD is ON.
 * It performs no runtime work; any effective macro mismatch fails the build.
 */
#include "hardware_config.h"
#include "servo_safety_config.h"
#include "wing_config.h"

#if !defined(SERVO_CENTER_LAB_BUILD) || (SERVO_CENTER_LAB_BUILD != 1U)
#error "servo_center_lab_guard.c is reserved for the isolated bench build."
#endif

_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U,
               "Bench center build requires the single-point safety window enabled.");
_Static_assert(SERVO_SAFETY_MIN_PULSE_US == 1500U
               && SERVO_SAFETY_MAX_PULSE_US == 1500U,
               "Bench center build must accept only 1500 us targets.");
_Static_assert(WING_PRESET_CONFIGURED == 0U,
               "Bench center build must keep the flapping preset task disabled.");
_Static_assert(HW_PWM_TIM_PERIOD == 3002U
               && HW_PWM_TIM_PRESCALER == 71U
               && HW_PWM_TIM_CLOCK_HZ == 72000000U
               && HW_PWM_TIM_TICK_US == 1U,
               "Bench center build must preserve the nominal 333 Hz TIM3 tick setup.");
