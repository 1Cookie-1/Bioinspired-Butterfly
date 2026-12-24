#include "test_framework.h"
#include "app_link.h"
#include "bsp_uart.h"
#include "servo_control.h"
#include "servo_safety_config.h"
#include "response_resources.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <stdio.h>
#include <string.h>

_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U,
               "Integration fixture requires the explicitly artificial enabled range.");
_Static_assert(SERVO_SAFETY_MIN_PULSE_US == 1200U
               && SERVO_SAFETY_MAX_PULSE_US == 1800U,
               "Integration fixture uses only the artificial 1200..1800 test range.");

static uint16_t next_id;

static void fresh_all(void)
{
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    fake_uart2_reset_capture();
    fake_uart1_reset_capture();
    fake_pwm_reset();
    fake_pwm_make_ready();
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
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls > 0, 1);
    TEST_ASSERT(already <= length);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, expected, already) == 0);
    while (fake_usart2_tx_captured_count < length) {
        TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_BUSY_TX);
        BSP_Uart_IrqHandler();
        if (fake_usart2_tx_captured_count < length) { BSP_Uart_TxPoll(); }
    }
    TEST_ASSERT_EQ_INT(huart2.gState, FAKE_UART_STATE_READY);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, length);
    TEST_ASSERT(memcmp(fake_usart2_tx_captured, expected, length) == 0);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
}

static void test_release_all_tickets(void)
{
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    fake_uart2_reset_capture();
}

static void assert_resources_free(void)
{
    for (uint8_t i = 0U; i < RESPONSE_RESOURCE_NORMAL_SLOTS; ++i) {
        Response_NormalSnapshot_t normal;
        TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(i, &normal), RESPONSE_RESULT_OK);
        TEST_ASSERT_EQ_INT(normal.state, RESPONSE_SLOT_FREE);
        TEST_ASSERT_EQ_INT(normal.length, 0U);
    }
    {
        Response_TerminalSnapshot_t terminal;
        Response_EmergencySnapshot_t emergency;
        TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
        TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
        TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(&emergency), RESPONSE_RESULT_OK);
        TEST_ASSERT_EQ_INT(emergency.state, RESPONSE_EMERGENCY_FREE);
    }
}

static void test_ping_and_syntax_errors(void)
{
    App_Link_Stats_t stats;

    fresh_all();
    deliver("P\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PONG\r\n");
    test_release_all_tickets();
    assert_resources_free();
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    deliver("X\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("ERR,COMMAND\r\n");
    test_release_all_tickets();
    deliver("L\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("ERR,PARAM\r\n");
    test_release_all_tickets();
    assert_resources_free();
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.servo_execute_calls, 0U);
    TEST_ASSERT_EQ_INT(stats.stop_all_calls, 0U);
    TEST_ASSERT_EQ_INT(next_id, 1U);
}

static void test_sync_results_and_running_target_update(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;
    char expected[64];

    fresh_all();
    snprintf(expected, sizeof(expected), "REJECTED,%u,OUT_OF_RANGE\r\n", next_id);
    deliver("L1199\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx(expected);
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    {
        Response_ResourceStats_t stats;
        TEST_ASSERT_EQ_INT(ResponseResources_GetStats(&stats), RESPONSE_RESULT_OK);
        TEST_ASSERT_EQ_INT(stats.motion_reservations, 1U);
    }
    TEST_ASSERT_EQ_INT(next_id++, 1U);

    snprintf(expected, sizeof(expected), "STARTED,%u\r\n", next_id);
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx(expected);
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_LEFT, &left), ERR_OK);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(left.target_us, 1500U);
    TEST_ASSERT_EQ_INT(next_id++, 2U);

    snprintf(expected, sizeof(expected), "ACCEPTED,%u\r\n", next_id);
    deliver("L1600\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx(expected);
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_LEFT, &left), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_us, 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1600U);
    assert_resources_free();
    TEST_ASSERT_EQ_INT(next_id++, 3U);

    fresh_all();
    snprintf(expected, sizeof(expected), "STARTED,%u\r\n", next_id);
    deliver("B1200\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx(expected);
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    snprintf(expected, sizeof(expected), "ACCEPTED,%u\r\n", (unsigned)(next_id + 1U));
    deliver("B1800\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx(expected);
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1800U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1800U);
    assert_resources_free();
}

static void test_async_pending_to_single_started_terminal(void)
{
    Servo_Control_Status_t right;
    char pending[64];
    char started[64];

    fresh_all();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    test_release_all_tickets();
    next_id = 2U;
    snprintf(pending, sizeof(pending), "PENDING,%u\r\n", next_id);
    deliver("R1300\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx(pending);
    {
        int starts_before_service = fake_usart2_tx_start_calls;
        TEST_ASSERT(starts_before_service > 0);
        TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
        TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, starts_before_service);
    }
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 2U);
    fake_uart2_reset_capture();
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    snprintf(started, sizeof(started), "STARTED,%u\r\n", next_id);
    expect_tx(started);
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.target_us, 1300U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    assert_resources_free();
}

static void test_async_failure_single_failed_and_fault_drain(void)
{
    char pending[64];
    char failed[64];
    Response_ResourceStats_t stats;

    fresh_all();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    test_release_all_tickets();
    next_id = 2U;
    snprintf(pending, sizeof(pending), "PENDING,%u\r\n", next_id);
    deliver("R1300\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx(pending);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    fake_uart2_reset_capture();
    fake_pwm_block_updates = true;
    fake_pwm_advance_ms(7U); /* 9ms timeout: first Poll sees8ms <9, next 9ms */
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_BUSY);
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_TIMEOUT);
    App_Link_NotifyServoFault(ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    snprintf(failed, sizeof(failed), "FAILED,%u,TIMEOUT\r\n", next_id);
    TEST_ASSERT_EQ_INT(App_Link_HasCriticalWork(), 1);
    TEST_ASSERT(fake_usart2_tx_start_calls > 0); /* 故障报告已排入，不依赖后续终态发现 */
    expect_tx(failed);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_HasCriticalWork(), 0);
    assert_resources_free();
    /* 只发过一个PENDING和一个FAILED；重复Service不会再产生终态或重交。 */
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, strlen(failed));
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, strlen(failed));
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_GetStats(&stats), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(stats.motion_reservations, 2U);
}

static void test_stop_cancels_pending_in_order_then_no_old_terminal(void)
{
    char canceled[64];
    char stopped[64];
    char combined[160];

    fresh_all();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    test_release_all_tickets();
    next_id = 2U;
    deliver("R1300\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PENDING,2\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    fake_uart2_reset_capture();
    deliver("S\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(canceled, sizeof(canceled), "CANCELED,%u\r\n", next_id++);
    snprintf(stopped, sizeof(stopped), "STOPPED,%u\r\n", next_id++);
    snprintf(combined, sizeof(combined), "%s%s", canceled, stopped);
    expect_tx(combined);
    test_release_all_tickets();
    assert_resources_free();
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_ever_start_mask & 2U, 0U);
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PONG\r\n");
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
}

static void test_poll_completion_before_stop_emits_started_then_stopped(void)
{
    char expected[128];

    fresh_all();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    test_release_all_tickets();
    next_id = 2U;
    deliver("R1300\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PENDING,2\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    fake_uart2_reset_capture();
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    deliver("S\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "STARTED,%u\r\nSTOPPED,%u\r\n",
             next_id, (unsigned)(next_id + 1U));
    expect_tx(expected);
    test_release_all_tickets();
    assert_resources_free();
    TEST_ASSERT_EQ_INT(strstr(expected, "CANCELED") == NULL, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
}

static void test_b_mid_failure_only_one_failed(void)
{
    char expected[64];

    fresh_all();
    fake_pwm_fail_start = 1; /* first channel enabled then second HAL start fails */
    deliver("B1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "FAILED,%u,HW_FAULT\r\n", next_id);
    expect_tx(expected);
    test_release_all_tickets();
    assert_resources_free();
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0); /* release helper reset counters */
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    fake_pwm_fail_start = -1;
}

static void test_b_mixed_pending_generates_one_started_terminal(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fresh_all();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    test_release_all_tickets();
    next_id = 2U;
    deliver("B1700\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PENDING,2\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 2U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1700U);
    fake_uart2_reset_capture();
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    expect_tx("STARTED,2\r\n");
    test_release_all_tickets();
    assert_resources_free();
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_LEFT, &left), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1700U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1700U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
}

static void test_ping_congestion_keeps_consuming_rx_bounded(void)
{
    App_Link_Stats_t stats;
    uint32_t base;

    fresh_all();
    for (unsigned i = 0U; i < 3U; ++i) {
        deliver("P\n");
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    }
    for (unsigned i = 0U; i < 10U; ++i) { deliver("P\n"); }
    base = App_Link_GetRxCount();
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + 20U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&stats), ERR_OK);
    TEST_ASSERT(stats.ordinary_dropped_no_resource > 0U);
    /* 接收未被暂停：再输入一条动作仍能读取，资源满时只丢回复、不调用执行层。 */
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetRxCount(), base + 26U);
    TEST_ASSERT_EQ_INT(stats.servo_execute_calls, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
}

static void test_all_ordinary_slots_full_drops_without_execution_and_recovers(void)
{
    App_Link_Stats_t stats;
    char expected[64];

    fresh_all();
    for (unsigned i = 0U; i < 3U; ++i) {
        deliver("P\n");
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 2U); /* RX中断也推进了已入环字节 */
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 3);
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.motion_dropped_no_resource, 1U);
    TEST_ASSERT_EQ_INT(stats.servo_execute_calls, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT(fake_usart2_tx_captured_count >= 2U);
    for (unsigned i = 0U; i < 3U; ++i) {
        Response_NormalSnapshot_t snapshot;
        TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot((uint8_t)i, &snapshot),
                           RESPONSE_RESULT_OK);
        TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED);
        TEST_ASSERT_EQ_INT(snapshot.txn_id, 0U);
    }
    expect_tx("PONG\r\nPONG\r\nPONG\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    assert_resources_free();
    fake_uart2_reset_capture();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(expected, sizeof(expected), "STARTED,%u\r\n", next_id++);
    expect_tx(expected);
    test_release_all_tickets();
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
}

static void test_s_runs_with_ordinary_slots_full_and_e_overflow_keeps_old(void)
{
    Response_EmergencySnapshot_t before;
    Response_ResourceStats_t stats;
    App_Link_Stats_t app_stats;
    char stopped[64];

    fresh_all();
    for (unsigned i = 0U; i < 3U; ++i) {
        deliver("P\n");
        TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&app_stats), ERR_OK);
    TEST_ASSERT_EQ_INT(app_stats.ordinary_dropped_no_resource, 0U);
    deliver("S\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    snprintf(stopped, sizeof(stopped), "STOPPED,%u\r\n", next_id);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&app_stats), ERR_OK);
    TEST_ASSERT_EQ_INT(app_stats.stop_all_calls, 1U);
    TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(&before), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(before.state, RESPONSE_EMERGENCY_BSP_OWNED);
    TEST_ASSERT_EQ_INT(before.txn_id, next_id);

    /* E仍由第一条S结果占用：第二条S必须再次停两路，只计overflow不改旧内容。 */
    deliver("S\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 4);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_GetStats(&stats), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(stats.emergency_overflows, 1U);
    TEST_ASSERT_EQ_INT(stats.emergency_results_stored, 1U);
    {
        Response_EmergencySnapshot_t after;
        TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(&after), RESPONSE_RESULT_OK);
        TEST_ASSERT_EQ_INT(after.generation, before.generation);
        TEST_ASSERT_EQ_INT(after.txn_id, before.txn_id);
        TEST_ASSERT_EQ_INT(after.length, before.length);
        TEST_ASSERT(memcmp(after.payload, before.payload, before.length) == 0);
    }
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&app_stats), ERR_OK);
    TEST_ASSERT_EQ_INT(app_stats.stop_all_calls, 2U);
    expect_tx("PONG\r\nPONG\r\nPONG\r\nSTOPPED,1\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    assert_resources_free();
    (void)stopped;
}

static void test_uart_no_space_retries_same_frame_without_duplication(void)
{
    Response_NormalSnapshot_t snapshot;
    fresh_all();
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)'A'), ERR_OK);
    for (unsigned i = 0U; i < BSP_UART_TX_CAPACITY; ++i) {
        TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)(i + 1U)), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 0U);
    fake_uart1_reset_capture();
    fake_uart2_reset_capture();
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1); /* Service started next queued filler */
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 1U); /* RX IRQ also completed old active */
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(snapshot.length, 6U);
    TEST_ASSERT(memcmp(snapshot.payload, "PONG\r\n", 6U) == 0);
    /* 保持同一READY帧，只泵现有UART；每次释放一个字节但空间尚不足。 */
    BSP_Uart_IrqHandler();
    BSP_Uart_TxPoll();
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    while (BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2) < 6U) {
        BSP_Uart_IrqHandler();
        BSP_Uart_TxPoll();
    }
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED);
    while (huart2.gState == FAKE_UART_STATE_BUSY_TX || BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2) < 128U) {
        if (huart2.gState == FAKE_UART_STATE_BUSY_TX) { BSP_Uart_IrqHandler(); }
        BSP_Uart_TxPoll();
    }
    TEST_ASSERT(fake_usart2_tx_captured_count >= 135U);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 135U);
    TEST_ASSERT(memcmp(&fake_usart2_tx_captured[129], "PONG\r\n", 6U) == 0);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    assert_resources_free();
}

static void test_start_failed_is_terminal_not_retry_and_abort_releases(void)
{
    Response_NormalSnapshot_t snapshot;
    App_Link_Stats_t stats;

    fresh_all();
    fake_usart2_force_error_remaining = 1;
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(snapshot.length, 6U);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1); /* no resubmit of committed frame */
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    App_Link_OnTransportAbort();
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT); /* BSP保留错误供诊断，不能伪报可发 */
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.ordinary_dropped_no_resource, 0U);
}

static void test_abort_invalidates_tickets_before_release(void)
{
    Response_NormalSnapshot_t snapshot;

    fresh_all();
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED); /* PENDING Ticket不提前释放 */
    /* 即使误调清理钩子，只要Abort未改变generation，仍不得释放BSP_OWNED。 */
    App_Link_OnTransportAbort();
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_HasCriticalWork(), 0); /* 普通PONG不是关键事务 */
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK); /* 旧Ticket INVALID只释放它自己的槽 */
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    /* Abort/reinit新generation可正常发送；旧Ticket对象已随旧槽清理，不可能释放新槽。 */
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    fake_uart2_reset_capture();
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PONG\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
}

static void block_usart2_with_raw_frames(void)
{
    TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)'A'), ERR_OK);
    for (unsigned i = 0U; i < BSP_UART_TX_CAPACITY; ++i) {
        TEST_ASSERT_EQ_INT(BSP_Uart_WriteByte((uint8_t)(i + 1U)), ERR_OK);
    }
    TEST_ASSERT_EQ_INT(BSP_Uart_GetTxFree(BSP_UART_INSTANCE_USART2), 0U);
}

static void latch_uart_channel_error(void)
{
    fake_uart_inject_error(HAL_UART_ERROR_FE);
    BSP_Uart_IrqHandler();
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_HW_FAULT);
}

static void abort_and_cleanup_app_link(void)
{
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK);
    App_Link_OnTransportAbort();
}

static void test_channel_error_cleans_ready_ordinary_only_after_abort(void)
{
    Response_NormalSnapshot_t snapshot;

    fresh_all();
    block_usart2_with_raw_frames();
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(snapshot.length, 6U);
    TEST_ASSERT(memcmp(snapshot.payload, "PONG\r\n", 6U) == 0);
    latch_uart_channel_error();
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT);
    /* 非接受型错误没有BSP所有权，但资源须保留到Abort清理钩子确认。 */
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    abort_and_cleanup_app_link();
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(snapshot.length, 0U);
    assert_resources_free();
}

static void test_not_initialized_error_cleans_ready_ordinary(void)
{
    Response_NormalSnapshot_t snapshot;

    fresh_all();
    block_usart2_with_raw_frames();
    deliver("P\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(BSP_Uart_Abort(), ERR_OK); /* 模拟提交前发送实例已不可用 */
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    App_Link_OnTransportAbort();
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(snapshot.length, 0U);
    assert_resources_free();
}

static void test_channel_error_cleans_started_motion_ready_and_token(void)
{
    Response_NormalSnapshot_t snapshot;
    Response_TerminalSnapshot_t terminal;
    App_Link_Stats_t stats;

    fresh_all();
    block_usart2_with_raw_frames();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(snapshot.txn_id, 1U);
    TEST_ASSERT(memcmp(snapshot.payload, "STARTED,1\r\n", 11U) == 0);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    latch_uart_channel_error();
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_READY);
    TEST_ASSERT_EQ_INT(ResponseResources_IsMotionTokenValid(&(Response_MotionToken_t){0}), 0);
    abort_and_cleanup_app_link();
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(snapshot.length, 0U);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    assert_resources_free();
    TEST_ASSERT_EQ_INT(App_Link_GetStats(&stats), ERR_OK);
    TEST_ASSERT_EQ_INT(stats.servo_execute_calls, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
}

static void test_start_failed_pending_abort_leaves_no_terminal_reservation(void)
{
    Response_NormalSnapshot_t snapshot;
    Response_TerminalSnapshot_t terminal;

    fresh_all();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    test_release_all_tickets();
    next_id = 2U;
    fake_usart2_force_error_remaining = 1;
    deliver("R1300\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ServoControl_GetPendingMask(), 2U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_BSP_OWNED);
    TEST_ASSERT_EQ_INT(snapshot.txn_id, 2U);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_RESERVED);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 2U);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT); /* START_FAILED不能重交 */
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 1);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_RESERVED);
    abort_and_cleanup_app_link();
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 0U);
    TEST_ASSERT_EQ_INT(App_Link_HasCriticalWork(), 0);
    assert_resources_free();
}

static void test_channel_error_cleans_filled_terminal(void)
{
    Response_NormalSnapshot_t snapshot;
    Response_TerminalSnapshot_t terminal;

    fresh_all();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("STARTED,1\r\n");
    test_release_all_tickets();
    next_id = 2U;
    deliver("R1300\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_tx("PENDING,2\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    fake_uart2_reset_capture();
    block_usart2_with_raw_frames();
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_OK);
    TEST_ASSERT_EQ_INT(ResponseResources_GetNormalSnapshot(0U, &snapshot), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(snapshot.state, RESPONSE_SLOT_FREE);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 2U);
    TEST_ASSERT(memcmp(terminal.payload, "STARTED,2\r\n", 11U) == 0);
    latch_uart_channel_error();
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FILLED);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 2U);
    abort_and_cleanup_app_link();
    TEST_ASSERT_EQ_INT(ResponseResources_GetTerminalSnapshot(&terminal), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(terminal.state, RESPONSE_TERMINAL_FREE);
    TEST_ASSERT_EQ_INT(terminal.txn_id, 0U);
    TEST_ASSERT_EQ_INT(terminal.length, 0U);
    assert_resources_free();
    TEST_ASSERT_EQ_INT(App_Link_HasCriticalWork(), 0);
}

static void test_channel_error_cleans_emergency_ready(void)
{
    Response_EmergencySnapshot_t emergency;

    fresh_all();
    block_usart2_with_raw_frames();
    deliver("S\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(&emergency), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(emergency.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(emergency.txn_id, 1U);
    TEST_ASSERT_EQ_INT(emergency.length, 11U);
    TEST_ASSERT(memcmp(emergency.payload, "STOPPED,1\r\n", 11U) == 0);
    latch_uart_channel_error();
    TEST_ASSERT_EQ_INT(App_Link_Service(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(&emergency), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(emergency.state, RESPONSE_EMERGENCY_READY);
    TEST_ASSERT_EQ_INT(emergency.txn_id, 1U);
    abort_and_cleanup_app_link();
    TEST_ASSERT_EQ_INT(ResponseResources_GetEmergencySnapshot(&emergency), RESPONSE_RESULT_OK);
    TEST_ASSERT_EQ_INT(emergency.state, RESPONSE_EMERGENCY_FREE);
    TEST_ASSERT_EQ_INT(emergency.length, 0U);
    assert_resources_free();
    TEST_ASSERT_EQ_INT(App_Link_HasCriticalWork(), 0);
}

int main(void)
{
    fake_uart_reset();
    fake_pwm_reset();
    fake_pwm_make_ready();
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);

    test_ping_and_syntax_errors();
    test_sync_results_and_running_target_update();
    test_async_pending_to_single_started_terminal();
    test_async_failure_single_failed_and_fault_drain();
    test_stop_cancels_pending_in_order_then_no_old_terminal();
    test_poll_completion_before_stop_emits_started_then_stopped();
    test_b_mid_failure_only_one_failed();
    test_b_mixed_pending_generates_one_started_terminal();
    test_ping_congestion_keeps_consuming_rx_bounded();
    test_all_ordinary_slots_full_drops_without_execution_and_recovers();
    test_s_runs_with_ordinary_slots_full_and_e_overflow_keeps_old();
    test_uart_no_space_retries_same_frame_without_duplication();
    test_start_failed_is_terminal_not_retry_and_abort_releases();
    test_abort_invalidates_tickets_before_release();
    test_channel_error_cleans_ready_ordinary_only_after_abort();
    test_not_initialized_error_cleans_ready_ordinary();
    test_channel_error_cleans_started_motion_ready_and_token();
    test_start_failed_pending_abort_leaves_no_terminal_reservation();
    test_channel_error_cleans_filled_terminal();
    test_channel_error_cleans_emergency_ready();
    TEST_SUMMARY();
}
