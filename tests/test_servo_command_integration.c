#include "test_framework.h"
#include "app_link.h"
#include "bsp_uart.h"
#include "servo_control.h"
#include "servo_safety_config.h"
#include "stm32f1xx_hal.h"
#include "usart.h"
#include <string.h>

_Static_assert(SERVO_SAFETY_RANGE_ENABLED == 1U,
               "Integration fixture requires the explicitly artificial enabled range.");
_Static_assert(SERVO_SAFETY_MIN_PULSE_US == 1200U
               && SERVO_SAFETY_MAX_PULSE_US == 1800U,
               "Integration fixture uses only the artificial 1200..1800 test range.");

static void deliver(const char *text)
{
    for (size_t i = 0U; text[i] != '\0'; ++i) {
        fake_uart_inject_rx((uint8_t)text[i]);
        BSP_Uart_IrqHandler();
    }
}

static void expect_response(const char *expected)
{
    size_t length = strlen(expected);

    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls > 0, 1);
    for (size_t i = 0U; i < length; ++i) {
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, i);
        BSP_Uart_IrqHandler();
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, i + 1U);
        TEST_ASSERT_EQ_INT(fake_usart2_tx_captured[i], (uint8_t)expected[i]);
        BSP_Uart_TxPoll();
    }
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, length);
    TEST_ASSERT_EQ_INT(BSP_Uart_GetError(), ERR_OK);
}

static void fresh_command_capture(void)
{
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK); /* 排空可能剩余的 UART/待启动事务 */
    fake_uart2_reset_capture();
    fake_uart1_reset_capture();
    fake_pwm_clear_calls();
}

int main(void)
{
    Servo_Control_Status_t left;
    Servo_Control_Status_t right;

    fake_uart_reset();
    fake_pwm_reset();
    fake_pwm_make_ready();
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Uart_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_DebugUart_Init(), ERR_OK);
    fake_pwm_clear_calls();

    /* P 只经通信响应路径，绝不因执行层改变 PWM。 */
    fresh_command_capture();
    deliver("P\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_response("PONG\r\n");
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);

    /* L：手机字节经 parser → App_Link → 执行层 → Servo → BSP 仅启动左路。 */
    fresh_command_capture();
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_response("OK,PARSED\r\n");
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_LEFT, &left), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_us, 1500U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);

    /*
     * R：左路运行，右路先预设并进入非阻塞 START_PENDING；自然更新后
     * 主循环的 ServoControl_Poll 才使能右路，左路参数保持。
     */
    fresh_command_capture();
    deliver("R1300\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_response("OK,PARSED\r\n");
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_START_PENDING);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(ServoControl_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_RUNNING);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 2U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);

    /* B：两路都运行只写两路预装载，自然更新后同时变为 1750；不重复启动。 */
    fresh_command_capture();
    deliver("B1750\r\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_response("OK,PARSED\r\n");
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1750U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 1750U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1300U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1750U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 1750U);

    /* S：经专用执行层 → Servo_Stop 实际停止 CH1/CH2，不是回中。 */
    fresh_command_capture();
    deliver("S\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_response("OK,PARSED\r\n");
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_LEFT, &left), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_RIGHT, &right), ERR_OK);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(right.state, SERVO_CONTROL_OFF);
    TEST_ASSERT_EQ_INT(left.target_valid, 0);
    TEST_ASSERT_EQ_INT(right.target_valid, 0);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);

    /* 合法语法但越界：仍回复语法已解析，但执行层不写/不启动 PWM。 */
    fresh_command_capture();
    deliver("L1199\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_OK);
    expect_response("OK,PARSED\r\n");
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);

    /* 硬件启动失败：不向手机回复成功文本；管理故障交给 App 故障边界。 */
    fresh_command_capture();
    fake_pwm_fail_start = 0;
    deliver("L1500\n");
    TEST_ASSERT_EQ_INT(App_Link_Poll(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_start_calls, 0);
    TEST_ASSERT_EQ_INT(fake_usart2_tx_captured_count, 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(ServoControl_GetChannelStatus(SERVO_ID_LEFT, &left), ERR_OK);
    TEST_ASSERT_EQ_INT(left.state, SERVO_CONTROL_OFF);
    fake_pwm_fail_start = -1;
    TEST_ASSERT_EQ_INT(ServoControl_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(ServoControl_GetFault(), ERR_OK);
    TEST_SUMMARY();
}
