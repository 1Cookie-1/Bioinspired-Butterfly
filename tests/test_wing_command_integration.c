#include "test_framework.h"
#include "app_link.h"
#include "bsp_uart.h"
#include "servo_control.h"
#include "servo_safety_config.h"
#include "wing_control.h"
#include "wing_config.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>

_Static_assert(WING_PRESET_CONFIGURED == 1U, "Wing integration uses synthetic preset config.");
_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U,
               "Wing integration uses an explicitly artificial safety range only.");
_Static_assert(SERVO_SAFETY_MIN_PULSE_US == 1200U
               && SERVO_SAFETY_MAX_PULSE_US == 1800U,
               "Wing integration test range is synthetic 1200..1800 us.");

static uint16_t next_id;

static void fresh_all(void)
{
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    fake_uart2_reset_capture();
    fake_uart1_reset_capture();
    fake_pwm_reset();
    fake_pwm_make_ready();
    WingControl_Init();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    App_Link_Init();
    next_id = 1U;
    fake_uart2_reset_capture();
    fake_uart1_reset_capture();
}

static void deliver(const char *text)
{
    for (size_t i = 0U; text[i] != '\0'; ++i) {
        fake_uart_inject_rx((uint8_t)text[i]);
        BSP_Uart_IrqHandler();
    }
}

static void expect_tx(const char *expected)
{
    size_t length = strlen(expected);
    size_t already = fake_usart2_tx_captured_count;
    TEST_ASSERT(already <= length);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, expected, already) == 0);
    while (fake_usart2_tx_captured_count < length
           && huart2.gState == FAKE_UART_STATE_BUSY_TX) {
        BSP_Uart_IrqHandler();
        if (fake_usart2_tx_captured_count < length) { BSP_Uart_TxPoll(); }
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, length);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, expected, length) == 0);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    fake_uart2_reset_capture();
}

static void complete_start_and_emit_started(TimeMs_t anchor, unsigned id)
{
    char expected[32];

    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask() & 2U, 2U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(anchor), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "STARTED,%u\r\n", id);
    expect_tx(expected);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
}

static void start_to_running(TimeMs_t anchor)
{
    char expected[32];

    deliver("START\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "PENDING,%u\r\n", next_id);
    expect_tx(expected);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    complete_start_and_emit_started(anchor, next_id);
    ++next_id;
}

static void test_start_pending_started_phase_duplicate_and_stop(void)
{
    int starts;
    unsigned id;
    char expected[48];

    fresh_all();
    id = next_id;
    deliver("START\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "PENDING,%u\r\n", id);
    expect_tx(expected);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 2U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1430U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(starts, 1);

    /* While pending, START is idempotent and cannot consume another transaction. */
    deliver("START\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PENDING,1\r\n");
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1430U);
    TEST_ASSERT_EQ_INT(next_id, id);

    complete_start_and_emit_started(1000U, id);
    next_id++;
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1430U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1019U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1320U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1336U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1442U);

    /* Duplicate while RUNNING gets ACCEPTED and does not reset anchor/start hardware. */
    starts = fake_pwm_starts;
    deliver("START\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "ACCEPTED,%u\r\n", next_id);
    expect_tx(expected);
    ++next_id;
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1336U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1442U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1040U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1352U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1454U);

    /* STOP clears the wing task first, then the existing stop-all path turns PWM off. */
    deliver("STOP\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "STOPPED,%u\r\n", next_id);
    expect_tx(expected);
    ++next_id;
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Poll(1060U), ERR_OK);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1500U), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
}

static void test_s_cancels_task_during_running_and_pending(void)
{
    unsigned id;
    char expected[64];
    int starts;

    /* S while RUNNING shares STOP's cancellation and old protocol behavior. */
    fresh_all();
    start_to_running(2000U);
    TEST_ASSERT_EQ_INT(WingControl_Poll(2020U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0] > 0U, 1);
    id = next_id;
    deliver("S\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "STOPPED,%u\r\n", id);
    expect_tx(expected);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Poll(2040U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);

    /* STOP while start is pending cancels the task and its PENDING transaction. */
    fresh_all();
    deliver("START\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PENDING,1\r\n");
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    deliver("STOP\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("CANCELED,1\r\nSTOPPED,2\r\n");
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(WingControl_Poll(5000U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
}

static void test_start_rejected_when_manual_controls_active(void)
{
    unsigned id;
    int starts;

    fresh_all();
    deliver("B1400\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    ++next_id; /* B consumed transaction 1; START uses the next ID. */
    id = next_id;
    starts = fake_pwm_starts;
    deliver("START\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    {
        char expected[48];
        snprintf(expected, sizeof(expected), "REJECTED,%u,BUSY\r\n", id);
        expect_tx(expected);
    }
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
}

static void test_left_start_failure_returns_failed_and_no_task(void)
{
    int starts;

    fresh_all();
    fake_pwm_fail_start = 0;
    deliver("START\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("FAILED,1,HW_FAULT\r\n");
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_FAULTED);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(starts, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    /* Further main-loop-like calls cannot write or start the failed task. */
    TEST_ASSERT_EQ_INT(WingControl_Poll(1000U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
}

static void test_right_start_failure_after_pending_returns_failed(void)
{
    int starts;

    fresh_all();
    fake_pwm_fail_start = 1;
    deliver("START\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PENDING,1\r\n");
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 2U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    starts = fake_pwm_starts;
    TEST_ASSERT_EQ_INT(starts, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    /*
     * Real App_Loop checks ServoControl fault before WingControl_Poll and drains
     * the pending terminal; App_Fault_Handler then cancels the wing task.
     */
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("FAILED,1,HW_FAULT\r\n");
    WingControl_Stop(); /* App_Fault_Handler cancellation verified by test_app */
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_Poll(1020U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
}

static void test_stopall_failure_returns_failed_and_task_stays_cancelled(void)
{
    unsigned id;
    char expected[48];
    int starts;
    uint32_t left_before;
    uint32_t right_before;

    fresh_all();
    start_to_running(2000U);
    id = next_id;
    fake_pwm_fail_stop = 0;
    deliver("STOP\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "FAILED,%u,HW_FAULT\r\n", id);
    expect_tx(expected);
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    starts = fake_pwm_starts;
    left_before = fake_tim3.compare[0];
    right_before = fake_tim3.compare[1];
    TEST_ASSERT_EQ_INT(WingControl_Poll(2020U), ERR_OK); /* task OFF, no rewrite */
    TEST_ASSERT_EQ_INT(WingControl_Poll(2400U), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, starts);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], left_before);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], right_before);
}

static void test_repeated_stop_is_idempotent(void)
{
    fresh_all();
    deliver("STOP\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STOPPED,1\r\n");
    deliver("STOP\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STOPPED,2\r\n");
    TEST_ASSERT_EQ_INT(WingControl_GetState(), WING_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(WingControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
}

int main(void)
{
    test_start_pending_started_phase_duplicate_and_stop();
    test_s_cancels_task_during_running_and_pending();
    test_start_rejected_when_manual_controls_active();
    test_left_start_failure_returns_failed_and_no_task();
    test_right_start_failure_after_pending_returns_failed();
    test_stopall_failure_returns_failed_and_task_stays_cancelled();
    test_repeated_stop_is_idempotent();
    TEST_SUMMARY();
}
