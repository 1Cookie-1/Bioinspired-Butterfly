#include "test_framework.h"
#include "servo_control.h"
#include "servo_safety_config.h"
#include "servo.h"
#include "bsp_pwm.h"
#include "hardware_config.h"
#include "stm32f1xx_hal.h"

_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U
               && SERVO_SAFETY_MIN_PULSE_US == 1200U
               && SERVO_SAFETY_MAX_PULSE_US == 1800U,
               "Pending-stop regression uses the artificial enabled test range only.");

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

static void status(Servo_Id_e id, Servo_Control_Status_t *value)
{
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(id, value), ERR_OK);
}

static void fresh_ready(void)
{
    fake_pwm_reset();
    fake_pwm_make_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
}

/* Left running + right pending is the common setup for local cancellation tests. */
static void left_running_right_pending(void)
{
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1500U), ERR_OK);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, 1300U), ERR_BUSY);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNEL_MASK(SERVO_ID_RIGHT));
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), BSP_PWM_CHANNEL_MASK(BSP_PWM_CH2));
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
}

/*
 * CH3 is outside ServoControl's managed pair. Keeping it active supplies natural
 * UEV while both managed outputs are still disabled, so B creates a two-bit wait.
 */
static void ch3_active_and_both_pending(void)
{
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH3, 1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH3), ERR_OK);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_BOTH_PULSE, 1500U), ERR_BUSY);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNELS_ALL);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(),
                       BSP_PWM_CHANNEL_MASK(BSP_PWM_CH1)
                           | BSP_PWM_CHANNEL_MASK(BSP_PWM_CH2));
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC3E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
}

static void test_stop_left_keeps_right_pending_while_timer_stops(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    left_running_right_pending();
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_LEFT), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(left.target_us, 0U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(right.target_valid, 1);
    TEST_ASSERT_EQ_INT(right.target_us, 1300U);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNEL_MASK(SERVO_ID_RIGHT));
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), BSP_PWM_CHANNEL_MASK(BSP_PWM_CH2));
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
}

static void test_stop_right_cancels_only_right_left_continues(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    left_running_right_pending();
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_RIGHT), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(left.target_valid, 1);
    TEST_ASSERT_EQ_INT(left.target_us, 1500U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_us, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
}

static void test_surviving_right_starts_after_left_stop_turns_timer_off(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    left_running_right_pending();
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.target_valid, 1);
    TEST_ASSERT_EQ_INT(right.target_us, 1300U);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 2U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
}

static void test_both_pending_stop_left_keeps_right_and_other_pwm(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    ch3_active_and_both_pending();
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_LEFT), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(right.target_valid, 1);
    TEST_ASSERT_EQ_INT(right.target_us, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNEL_MASK(SERVO_ID_RIGHT));
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), BSP_PWM_CHANNEL_MASK(BSP_PWM_CH2));
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC3E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[2], 1000U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[2], 1000U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 2U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC3E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[2], 1000U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
}

static void test_both_pending_stop_right_keeps_left(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    ch3_active_and_both_pending();
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_RIGHT), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(left.target_valid, 1);
    TEST_ASSERT_EQ_INT(left.target_us, 1500U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNEL_MASK(SERVO_ID_LEFT));
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), BSP_PWM_CHANNEL_MASK(BSP_PWM_CH1));
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC3E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[2], 1000U);

    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC3E | TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[2], 1000U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
}

static void test_stop_all_and_fault_clear_whole_batch(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    ch3_active_and_both_pending();
    TEST_ASSERT_EQ_INT(ServoControl_StopAll(), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC3E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    fake_pwm_clear_calls();
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC3E);

    fresh_ready();
    ch3_active_and_both_pending();
    TEST_ASSERT_EQ_INT(ServoControl_HandleFault(ERR_HW_FAULT), ERR_OK);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC3E);
    fake_pwm_clear_calls();
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_LEFT_PULSE, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
}

static void test_stop_failure_cancels_all_and_never_restarts_survivor(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    left_running_right_pending();
    fake_pwm_clear_calls();
    fake_pwm_fail_stop = 0;
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_LEFT), ERR_HW_FAULT);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);

    fake_pwm_fail_stop = -1;
    fake_pwm_clear_calls();
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(execute(COMMAND_ID_RIGHT_PULSE, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(ServoControl_StopAll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
}

static void test_running_timer_timeout_boundary_preserved(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    left_running_right_pending();
    fake_pwm_block_updates = true;
    fake_pwm_advance_ms(7U); /* timeout is 9ms for 3003us period: 8ms elapsed <9 */
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_BUSY);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNEL_MASK(SERVO_ID_RIGHT));
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), BSP_PWM_CHANNEL_MASK(BSP_PWM_CH2));
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1); /* only the initial left start */

    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_TIMEOUT);
    fake_pwm_block_updates = false;
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
}

static void test_stopped_timer_survivor_still_times_out(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    left_running_right_pending();
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), BSP_PWM_CHANNEL_MASK(BSP_PWM_CH2));
    fake_pwm_clear_calls();
    fake_pwm_advance_ms(8U); /* No UEV; Poll's HAL_GetTick makes elapsed 9ms. */

    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_TIMEOUT);
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
}

static void test_synchronous_start_keeps_its_batch_reset_semantics(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    left_running_right_pending();
    fake_pwm_clear_calls();

    /* The old synchronous API deliberately cancels async bookkeeping and waits. */
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH2), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_GetPendingStartMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 2U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /*
     * Synchronous start only updates BSP. A legacy manager pending bit is not
     * auto-healed; this documents that callers must not mix the two APIs.
     */
    status(SERVO_ID_LEFT, &left);
    status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), SERVO_CHANNEL_MASK(SERVO_ID_RIGHT));
    /* BSP was called directly, bypassing ServoControl/Servo cache updates. */
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
}

int main(void)
{
    test_stop_left_keeps_right_pending_while_timer_stops();
    test_stop_right_cancels_only_right_left_continues();
    test_surviving_right_starts_after_left_stop_turns_timer_off();
    test_both_pending_stop_left_keeps_right_and_other_pwm();
    test_both_pending_stop_right_keeps_left();
    test_stop_all_and_fault_clear_whole_batch();
    test_stop_failure_cancels_all_and_never_restarts_survivor();
    test_running_timer_timeout_boundary_preserved();
    test_stopped_timer_survivor_still_times_out();
    test_synchronous_start_keeps_its_batch_reset_semantics();
    TEST_SUMMARY();
}
