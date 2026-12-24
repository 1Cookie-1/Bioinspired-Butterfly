#include "test_framework.h"
#include "servo_control.h"
#include "servo_safety_config.h"
#include "servo.h"
#include "hardware_config.h"
#include "stm32f1xx_hal.h"

static Command_ParseResult_t command(Command_Id_e id, uint32_t value)
{
    Command_ParseResult_t parsed = {COMMAND_PARSE_OK, id, value};
    return parsed;
}

static void get_status(Servo_Id_e id, Servo_Control_Status_t *status)
{
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(id, status), ERR_OK);
}

static void fresh_ready(void)
{
    fake_pwm_reset();
    fake_pwm_make_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
}

#if !SERVO_SAFETY_RANGE_ENABLED

static void test_default_policy_disables_all_motion(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);

    parsed = command(COMMAND_ID_PING, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);

    parsed = command(COMMAND_ID_LEFT_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_NOT_SUPPORTED);
    parsed.id = COMMAND_ID_RIGHT_PULSE;
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_NOT_SUPPORTED);
    parsed.id = COMMAND_ID_BOTH_PULSE;
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, 1200U), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_RIGHT, 1800U), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(ServoControl_Start(SERVO_ID_LEFT), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(ServoControl_Start(SERVO_ID_RIGHT), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);

    /* S is a safe stop action and remains available when range is unconfirmed. */
    parsed = command(COMMAND_ID_STOP, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

#else

_Static_assert(SERVO_SAFETY_MIN_PULSE_US == 1200U,
               "This target tests the artificial 1200 us lower bound.");
_Static_assert(SERVO_SAFETY_MAX_PULSE_US == 1800U,
               "This target tests the artificial 1800 us upper bound.");

static void test_policy_and_preset_before_start(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Execute(NULL), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget((Servo_Id_e)-1, 1500U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_COUNT, 1500U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, 0U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, 1199U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, 1801U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, HW_PWM_TIM_PERIOD + 1U),
                       ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, UINT32_MAX), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(ServoControl_Start(SERVO_ID_LEFT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);

    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_LEFT, 1200U), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 1);
    TEST_ASSERT_EQ_INT(left.target_us, 1200U);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1200U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);

    TEST_ASSERT_EQ_INT(ServoControl_Start(SERVO_ID_LEFT), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1200U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);

    fake_pwm_clear_calls();
    parsed = command(COMMAND_ID_LEFT_PULSE, 1800U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(left.target_us, 1800U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1800U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1200U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1800U);

    fake_pwm_clear_calls();
    parsed = command(COMMAND_ID_LEFT_PULSE, 1199U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1800U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1800U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_nonblocking_right_start_and_both_update(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    parsed = command(COMMAND_ID_LEFT_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    parsed = command(COMMAND_ID_LEFT_PULSE, 1400U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    fake_pwm_clear_calls();

    parsed = command(COMMAND_ID_RIGHT_PULSE, 1200U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_BUSY);
    get_status(SERVO_ID_RIGHT, &right);
    get_status(SERVO_ID_LEFT, &left);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(right.target_valid, 1);
    TEST_ASSERT_EQ_INT(right.target_us, 1200U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1200U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);

    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    parsed = command(COMMAND_ID_BOTH_PULSE, 1700U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_BUSY);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1200U);

    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1200U);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 2U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 1200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);

    /* B updates both running channels only through preload; same natural UEV applies both. */
    fake_pwm_clear_calls();
    parsed = command(COMMAND_ID_BOTH_PULSE, 1700U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1200U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1700U);

    /* Stop only right: left stays enabled. Restart without a fresh preset is refused. */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_RIGHT), ERR_OK);
    get_status(SERVO_ID_RIGHT, &right);
    get_status(SERVO_ID_LEFT, &left);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(ServoControl_Start(SERVO_ID_RIGHT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);

    parsed = command(COMMAND_ID_RIGHT_PULSE, 1600U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_BUSY);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1600U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_both_start_batch_and_s(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    parsed = command(COMMAND_ID_BOTH_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);

    fake_pwm_clear_calls();
    parsed = command(COMMAND_ID_PING, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);

    parsed = command(COMMAND_ID_STOP, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK); /* repeated S idempotent */
}

static void test_start_failure_is_latched_and_retry_blocked(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    fake_pwm_fail_start = 0;
    parsed = command(COMMAND_ID_LEFT_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_HW_FAULT);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);

    fake_pwm_fail_start = -1;
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_RIGHT, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    parsed = command(COMMAND_ID_PING, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    parsed = command(COMMAND_ID_STOP, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_stop_failure_does_not_claim_safe_off(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    parsed = command(COMMAND_ID_BOTH_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    fake_pwm_clear_calls();
    fake_pwm_fail_stop = 0;
    parsed = command(COMMAND_ID_STOP, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_HW_FAULT);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    /* 右路禁用但左路运行，右路影子值尚未被自然更新清零。 */
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1500U);

    fake_pwm_fail_stop = -1;
    fake_pwm_clear_calls();
    parsed = command(COMMAND_ID_BOTH_PULSE, 1700U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    /* 失败的 HAL Stop 已让 BSP 撤销左路预装载为 0，但有效值仍为 1500。 */
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    parsed = command(COMMAND_ID_STOP, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_pending_timeout_cancels_and_stops(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    parsed = command(COMMAND_ID_LEFT_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    fake_pwm_clear_calls();
    fake_pwm_block_updates = true;
    parsed = command(COMMAND_ID_RIGHT_PULSE, 1600U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_BUSY);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    fake_pwm_advance_ms(8U); /* Poll advances tick once: reaches9ms timeout */
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_TIMEOUT);
    fake_pwm_block_updates = false;
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_set_and_stop_failure_paths(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    parsed = command(COMMAND_ID_LEFT_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    fake_clock_enabled = false;
    TEST_ASSERT_EQ_INT(ServoControl_SetTarget(SERVO_ID_RIGHT, 1500U), ERR_INVALID_STATE);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_FAULTED);
    fake_clock_enabled = true;
    TEST_ASSERT_EQ_INT(ServoControl_StopAll(), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_fault_handler_stops_and_synchronizes(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    Command_ParseResult_t parsed;

    fresh_ready();
    parsed = command(COMMAND_ID_BOTH_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(ServoControl_HandleFault(ERR_HW_FAULT), ERR_OK);
    get_status(SERVO_ID_LEFT, &left);
    get_status(SERVO_ID_RIGHT, &right);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    fake_pwm_clear_calls();
    parsed = command(COMMAND_ID_RIGHT_PULSE, 1500U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    parsed = command(COMMAND_ID_PING, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&parsed), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

#endif

int main(void)
{
#if !SERVO_SAFETY_RANGE_ENABLED
    test_default_policy_disables_all_motion();
#else
    TEST_ASSERT_EQ_INT(SERVO_SAFETY_RANGE_ENABLED, 1U);
    TEST_ASSERT_EQ_INT(SERVO_SAFETY_MIN_PULSE_US, 1200U);
    TEST_ASSERT_EQ_INT(SERVO_SAFETY_MAX_PULSE_US, 1800U);
    test_policy_and_preset_before_start();
    test_nonblocking_right_start_and_both_update();
    test_both_start_batch_and_s();
    test_start_failure_is_latched_and_retry_blocked();
    test_stop_failure_does_not_claim_safe_off();
    test_pending_timeout_cancels_and_stops();
    test_set_and_stop_failure_paths();
    test_fault_handler_stops_and_synchronizes();
#endif
    TEST_SUMMARY();
}
