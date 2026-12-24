#include "test_framework.h"
#include "wing_config.h"
#include "wing_control.h"
#include "servo_safety_config.h"
#if WING_PRESET_CONFIGURED
#include "servo_control.h"
#include "stm32f1xx_hal.h"
#endif

#if !WING_PRESET_CONFIGURED

int main(void)
{
    WingControl_Init();
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_Poll(0U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(UINT32_MAX), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    WingControl_Stop();
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_NOT_SUPPORTED);
    TEST_SUMMARY();
}

#elif !SERVO_SAFETY_RANGE_ENABLED

static void fresh_safety_disabled(void)
{
    fake_pwm_reset();
    fake_pwm_make_ready();
    WingControl_Init();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
}

int main(void)
{
    fresh_safety_disabled();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_NOT_SUPPORTED);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_SUMMARY();
}

#else

/* These are SYNTHETIC host-test values from this target, not wing hardware data. */
_Static_assert(WING_PRESET_PERIOD_MS == 400U && WING_PRESET_UPDATE_MS == 20U,
               "Wing test fixture timing changed.");
_Static_assert(WING_PRESET_RIGHT_PHASE_MS == 150U,
               "Wing test fixture right phase changed.");
_Static_assert(WING_PRESET_LEFT_MIN_US == 1320U && WING_PRESET_LEFT_MAX_US == 1480U
               && WING_PRESET_RIGHT_MIN_US == 1340U && WING_PRESET_RIGHT_MAX_US == 1460U,
               "Wing test fixture pulse endpoints changed.");

static void fresh_ready(void)
{
    fake_pwm_reset();
    fake_pwm_make_ready();
    WingControl_Init();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
}

static void complete_pending_start(void)
{
    /* Right channel is waiting for a natural update while left is active. */
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
}

static void test_start_pending_then_both_running_and_phase_outputs(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask() & 1U, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask() & 2U, 2U);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_LEFT, &left), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(left.target_us, 1320U);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(right.target_us, 1430U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1430U);

    /* Long time passes while right is pending: no periodic target update yet. */
    TEST_ASSERT_EQ_INT(WingControl_Poll(5000U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1430U);

    complete_pending_start();
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1430U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1019U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1336U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1442U);
    /* Only preload changed before natural update; prior outputs stay active. */
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1430U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & (TIM_CCER_CC1E | TIM_CCER_CC2E),
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1336U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1442U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2); /* second channel starts via pending poll */
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    TEST_ASSERT_EQ_INT(WingControl_Poll(1240U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1448U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1346U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1440U), ERR_OK); /* wrapped phase 40 */
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1352U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1454U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
}

static void test_time_wrap_and_no_catchup_burst(void)
{
    const TimeMs_t start = 0xFFFFFF80U;

    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    complete_pending_start();
    TEST_ASSERT_EQ_INT(WingControl_Poll(start), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(WingControl_Poll(start + 120U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1416U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1418U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(start + 140U), ERR_OK); /* wrapped time */
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1432U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1406U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);

    /* A long delayed Poll computes current phase but does not replay missed ticks. */
    TEST_ASSERT_EQ_INT(WingControl_Poll(start + 420U), ERR_OK); /* elapsed 420 => phase20 */
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1336U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1442U);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1); /* only fixture completion above */
}

static void test_duplicate_start_does_not_restart_or_reset_phase(void)
{
    int starts;

    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY); /* pending duplicate */
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    complete_pending_start();
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1336U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1442U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_OK); /* running duplicate */
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1336U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1442U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1039U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1336U); /* original phase not reset */
    TEST_ASSERT_EQ_INT(WingControl_Poll(1040U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1352U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1454U);
}

static void test_stop_cancels_pending_and_running_then_poll_never_writes(void)
{
    uint32_t left_after_stop;
    uint32_t right_after_stop;
    int starts;

    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    WingControl_Stop();
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    complete_pending_start(); /* completes channel start already requested */
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Poll(1200U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1240U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(ServoControl_StopAll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & (TIM_CCER_CC1E | TIM_CCER_CC2E), 0U);

    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    complete_pending_start();
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_OK);
    WingControl_Stop();
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(ServoControl_StopAll(), ERR_OK);
    left_after_stop = fake_tim3.compare[0];
    right_after_stop = fake_tim3.compare[1];
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U + WING_PRESET_UPDATE_MS), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U + WING_PRESET_PERIOD_MS), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(UINT32_MAX), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], left_after_stop);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], right_after_stop);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & (TIM_CCER_CC1E | TIM_CCER_CC2E), 0U);
}

static void test_manual_running_is_rejected_and_servo_fault_stops_updates(void)
{
    Command_ParseResult_t manual = {COMMAND_PARSE_OK, COMMAND_ID_BOTH_PULSE, 1400U};
    uint32_t left_before;
    uint32_t right_before;
    int starts;

    fresh_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Execute(&manual), ERR_OK);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1400U);

    /* A real servo execution failure latches and no further periodic write occurs. */
    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    complete_pending_start();
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_OK);
    fake_pwm_fail_stop = 0;
    TEST_ASSERT_EQ_INT(ServoControl_Stop(SERVO_ID_LEFT), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    left_before = fake_tim3.compare[0];
    right_before = fake_tim3.compare[1];
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Poll(1040U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], left_before);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], right_before);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1060U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
}

static void test_left_start_failure_latches_without_periodic_writes(void)
{
    int starts;

    fresh_ready();
    fake_pwm_fail_start = 0; /* left HAL PWM start fails on the first attempt */
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(starts, 1);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1400U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    WingControl_Stop();
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1500U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
}

static void test_right_start_failure_after_pending_latches_without_writes(void)
{
    int starts;

    fresh_ready();
    fake_pwm_fail_start = 1; /* left starts; right HAL start fails when pending resolves */
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 2U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);

    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    /* ServoControl failure path is responsible for stopping; Wing not yet notified. */
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(starts, 2);

    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1400U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
}

static void test_stopall_failure_cancels_task_but_does_not_claim_hardware_off(void)
{
    int starts;
    uint32_t left_preload;
    uint32_t right_preload;

    fresh_ready();
    TEST_ASSERT_EQ_INT(WingControl_Start(), ERR_BUSY);
    complete_pending_start();
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_RUNNING);
    starts = fake_pwm_starts;
    fake_pwm_fail_stop = 0; /* left Servo stop fails; right stop can still execute */
    WingControl_Stop();
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(ServoControl_StopAll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    /* Failed stop cannot pretend the left output is off. */
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    left_preload = fake_tim3.compare[0];
    right_preload = fake_tim3.compare[1];
    TEST_ASSERT_EQ_INT(left_preload, 0U);
    TEST_ASSERT_EQ_INT(right_preload, 0U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_OK); /* OFF: task writer disabled */
    TEST_ASSERT_EQ_INT(WingControl_Poll(1400U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], left_preload);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], right_preload);
    /* A later explicit retry can still stop the hardware; task remains cancelled. */
    fake_pwm_fail_stop = -1;
    TEST_ASSERT_EQ_INT(ServoControl_HandleFault(ERR_HW_FAULT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1420U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
}

int main(void)
{
    test_start_pending_then_both_running_and_phase_outputs();
    test_time_wrap_and_no_catchup_burst();
    test_duplicate_start_does_not_restart_or_reset_phase();
    test_stop_cancels_pending_and_running_then_poll_never_writes();
    test_manual_running_is_rejected_and_servo_fault_stops_updates();
    test_left_start_failure_latches_without_periodic_writes();
    test_right_start_failure_after_pending_latches_without_writes();
    test_stopall_failure_cancels_task_but_does_not_claim_hardware_off();
    TEST_SUMMARY();
}

#endif
