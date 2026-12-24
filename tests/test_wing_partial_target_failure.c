#include "test_framework.h"
#include "servo_safety_config.h"
#include "servo_control.h"
#include "wing_config.h"
#include "wing_control.h"
#include "stm32f1xx_hal.h"
#include <stdint.h>

/*
 * TEST-ONLY synthetic preset: left endpoints are legal in the artificial
 * safety window, while the right initial target is intentionally out of range.
 * The right triangular target at phase 150 ms is:
 *   1900 + ((1960 - 1900) * 150 / 200) = 1945 us.
 * With the test safety range 1200..1800 us, the real ServoControl policy
 * rejects right SetTarget after left SetTarget has succeeded.
 * These values are not hardware parameters and are not in Config defaults.
 */
_Static_assert(WING_PRESET_CONFIGURED == 1U, "Partial-failure fixture needs synthetic wing config.");
_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U
               && SERVO_SAFETY_MIN_PULSE_US == 1200U
               && SERVO_SAFETY_MAX_PULSE_US == 1800U,
               "Partial-failure fixture uses only the artificial 1200..1800 us range.");
_Static_assert(WING_PRESET_LEFT_MIN_US == 1320U && WING_PRESET_LEFT_MAX_US == 1480U
               && WING_PRESET_RIGHT_MIN_US == 1900U && WING_PRESET_RIGHT_MAX_US == 1960U,
               "Unexpected synthetic endpoints for partial-failure fixture.");

static void fresh_ready(void)
{
    fake_pwm_reset();
    fake_pwm_make_ready();
    WingControl_Init();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
}

static void get_status(Servo_Id_e id, Servo_Control_Status_t *status)
{
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(id, status), ERR_OK);
}

/*
 * Characterize the real API first: left write is visible immediately, right
 * policy rejection is not a fatal lower-layer error, and it leaves the two
 * channels partially configured until the caller cleans up.
 */
static void test_actual_partial_settarget_semantics(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, 1320U), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 1);
    TEST_ASSERT_EQ_INT(left.target_us, 1320U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_us, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);

    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_RIGHT, 1945U),
                       ERR_INVALID_PARAM);
    /* Range policy rejects before Servo_SetPulseUs/fatal_failure: no fault latch. */
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 1);
    TEST_ASSERT_EQ_INT(left.target_us, 1320U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_us, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
}

static void test_wing_start_rolls_back_right_failure_without_task(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_INVALID_PARAM);
    /* Never entered RUNNING or even a persistent pending task. */
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(left.target_us, 0U);
    TEST_ASSERT_EQ_INT(right.target_us, 0U);

    /* Wing rollback used existing StopAll; no channel was started and all targets cleared. */
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);

    /* Poll in the same or later periods cannot revive a task or write targets. */
    TEST_ASSERT_EQ_INT(WingControl_Poll(0U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(20U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(420U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(UINT32_MAX), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
}

int main(void)
{
    test_actual_partial_settarget_semantics();
    test_wing_start_rolls_back_right_failure_without_task();
    TEST_SUMMARY();
}
