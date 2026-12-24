/*
 * Compile-time guard for the explicit bench-only L/R/B test build.
 * Added only when SERVO_BENCH_TEST_BUILD=ON with both validated range inputs.
 * No runtime code and no default pulse/range values live here.
 */
#include "hardware_config.h"
#include "servo_safety_config.h"
#include "wing_config.h"

#if !defined(SERVO_BENCH_TEST_BUILD) || (SERVO_BENCH_TEST_BUILD != 1U)
#error "servo_bench_test_guard.c is reserved for the explicit bench-test build."
#endif

#if defined(SERVO_CENTER_LAB_BUILD) && (SERVO_CENTER_LAB_BUILD != 0U)
#error "Servo bench-test build must not be combined with the 1500 us center lab build."
#endif

#if defined(WING_RESTRICTED_TRIAL_BUILD) && (WING_RESTRICTED_TRIAL_BUILD != 0U)
#error "Servo bench-test build must not be combined with the restricted wing trial."
#endif

_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U,
               "Bench-test build requires the explicitly supplied common safety range.");
_Static_assert(SERVO_SAFETY_MIN_PULSE_US > 0U
               && SERVO_SAFETY_MIN_PULSE_US <= SERVO_SAFETY_MAX_PULSE_US
               && SERVO_SAFETY_MAX_PULSE_US <= HW_PWM_TIM_PERIOD,
               "Bench-test safety range is not a valid timer-bounded range.");
_Static_assert(WING_PRESET_CONFIGURED == 0U,
               "Bench-test build must not enable the automatic wing preset task.");
_Static_assert(WING_PRESET_PERIOD_MS == 0U
               && WING_PRESET_UPDATE_MS == 0U
               && WING_PRESET_RIGHT_PHASE_MS == 0U
               && WING_PRESET_LEFT_MIN_US == 0U
               && WING_PRESET_LEFT_MAX_US == 0U
               && WING_PRESET_RIGHT_MIN_US == 0U
               && WING_PRESET_RIGHT_MAX_US == 0U,
               "Bench-test build must keep all automatic wing preset values unset.");
_Static_assert(HW_PWM_TIM_PERIOD == 3002U
               && HW_PWM_TIM_PRESCALER == 71U
               && HW_PWM_TIM_CLOCK_HZ == 72000000U
               && HW_PWM_TIM_TICK_US == 1U,
               "Bench-test build must preserve the nominal 333 Hz TIM3 tick setup.");
