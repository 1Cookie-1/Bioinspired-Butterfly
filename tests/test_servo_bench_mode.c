#include "test_framework.h"
#include "servo_safety_config.h"
#include "wing_config.h"
#include "hardware_config.h"
#include "servo_control.h"
#include "stm32f1xx_hal.h"

/*
 * Host-only bench-test configuration fixture: the synthetic common range is
 * [1300,1700] us. These numbers are not production or mechanical-safe values;
 * the firmware bench build receives its range from explicit CMake inputs.
 */
_Static_assert(SERVO_BENCH_TEST_BUILD == 1U, "Bench host fixture marker missing.");
_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U, "Bench fixture requires safety policy enabled.");
_Static_assert(SERVO_SAFETY_MIN_PULSE_US == 1300U
               && SERVO_SAFETY_MAX_PULSE_US == 1700U,
               "Unexpected synthetic bench host range.");
_Static_assert(WING_PRESET_CONFIGURED == 0U
               && WING_PRESET_PERIOD_MS == 0U
               && WING_PRESET_UPDATE_MS == 0U,
               "Bench fixture must keep automatic wing control disabled.");
_Static_assert(HW_PWM_TIM_PERIOD == 3002U
               && HW_PWM_TIM_PRESCALER == 71U
               && HW_PWM_TIM_TICK_US == 1U,
               "Bench fixture must keep the candidate333Hz timer units.");

static Command_ParseResult_t command(Command_Id_e id, uint32_t value)
{
    Command_ParseResult_t parsed = {COMMAND_PARSE_OK, id, value};
    return parsed;
}

static ErrorCode_e execute(Command_Id_e id, uint32_t value)
{
    Command_ParseResult_t parsed = command(id, value);
    return ServoControl_Execute(&parsed);
}

static void fresh_ready(void)
{
    fake_pwm_reset();
    fake_pwm_make_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
}

static void status(Servo_Id_e id, Servo_Control_Status_t *value)
{
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(id, value), ERR_OK);
}

static void test_ping_and_bench_configuration_do_not_create_motion(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    TEST_ASSERT_EQ_INT(SERVO_BENCH_TEST_BUILD, 1U);
    TEST_ASSERT_EQ_INT(WING_PRESET_CONFIGURED, 0U);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_PING, 0U), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
}

static void test_left_only_boundaries_updates_and_idle_hold(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    int starts;
    int natural_before;

    fresh_ready();
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1300U), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(left.target_valid, 1);
    TEST_ASSERT_EQ_INT(left.target_us, 1300U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_us, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);

    /* With no received command, time and frame events never create new targets. */
    starts = fake_pwm_starts;
    natural_before = fake_pwm_natural_updates;
    fake_pwm_advance_ms(500U);
    TEST_ASSERT(fake_pwm_natural_updates > natural_before);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);

    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1700U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts); /* running update does not restart */

    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1299U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1701U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    TEST_ASSERT_EQ_INT(left.target_us, 1700U);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
}

static void test_right_only_boundaries_and_no_left_activation(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, 1700U), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(left.target_us, 0U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.target_valid, 1);
    TEST_ASSERT_EQ_INT(right.target_us, 1700U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 2U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);

    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, 1300U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1700U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);

    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, 1299U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, 1701U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_both_channels_boundaries_and_stop_release_resources(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_BOTH_PULSE, 1300U), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(left.target_us, 1300U);
    TEST_ASSERT_EQ_INT(right.target_us, 1300U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E | TIM_CCER_CC2E);

    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_BOTH_PULSE, 1700U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1700U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);

    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_STOP, 0U), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);

    /* S and STOP share this stop ID; repeated stop is harmless and does not restart. */
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_STOP, 0U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    fake_pwm_advance_ms(100U);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
}

static void test_second_channel_pending_then_both_update(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1400U), ERR_OK);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, 1600U), ERR_BUSY);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(left.target_us, 1400U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(right.target_valid, 1);
    TEST_ASSERT_EQ_INT(right.target_us, 1600U);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNEL_MASK(SERVO_ID_RIGHT));
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);

    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1600U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);

    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_BOTH_PULSE, 1700U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1700U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1700U);
}

static void test_out_of_range_rejection_before_any_pwm_write(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    static const uint32_t invalid_pulses[] = {0U, 1299U, 1701U, 2500U, 3002U};

    fresh_ready();
    for (unsigned i = 0U; i < sizeof(invalid_pulses) / sizeof(invalid_pulses[0]); ++i) {
        TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, invalid_pulses[i]), ERR_INVALID_PARAM);
        TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, invalid_pulses[i]), ERR_INVALID_PARAM);
        TEST_ASSERT_EQ_INT(execute(COMMAND_ID_BOTH_PULSE, invalid_pulses[i]), ERR_INVALID_PARAM);
    }
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
}

static void test_start_fault_latches_and_blocks_further_targets(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    int starts;

    fresh_ready();
    fake_pwm_fail_start = 1; /* left starts, then right HAL start fails */
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_BOTH_PULSE, 1500U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
}

static void test_stop_failure_is_reported_and_not_faked_as_output_off(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    int starts;

    fresh_ready();
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1500U), ERR_OK);
    starts = fake_pwm_starts;
    fake_pwm_fail_stop = 0;
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_STOP, 0U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);

    fake_pwm_fail_stop = -1;
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_STOP, 0U), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1500U), ERR_INVALID_STATE);
}

int main(void)
{
    test_ping_and_bench_configuration_do_not_create_motion();
    test_left_only_boundaries_updates_and_idle_hold();
    test_right_only_boundaries_and_no_left_activation();
    test_both_channels_boundaries_and_stop_release_resources();
    test_second_channel_pending_then_both_update();
    test_out_of_range_rejection_before_any_pwm_write();
    test_start_fault_latches_and_blocks_further_targets();
    test_stop_failure_is_reported_and_not_faked_as_output_off();
    TEST_SUMMARY();
}
