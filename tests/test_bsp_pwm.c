#include "test_framework.h"
#include "bsp_pwm.h"
#include "hardware_config.h"
#include "tim.h"

int main(void)
{
    fake_pwm_reset();

    /* TIM3 未就绪：返回明确错误，不访问 HAL 或寄存器。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_Init(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Start(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    htim3.Instance = TIM3;
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_INVALID_STATE); /* clock still off */

    /* 模拟 MX_TIM3_Init：四路预装载/有效值为 1500，输出未使能。 */
    fake_pwm_make_ready();
    fake_pwm_clear_calls();
    fake_pwm_fail_stop = 0;
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 4);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 15U);
    for (unsigned i = 0U; i < 4U; ++i) {
        TEST_ASSERT_EQ_INT(fake_tim3.compare[i], 0U);
        TEST_ASSERT_EQ_INT(fake_tim3.active_compare[i], 0U);
    }
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_fail_stop = -1;

    /* 初始化必须只停止、不启动；输出全关时允许用 UG 把预装载零提交。 */
    fake_pwm_make_ready();
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 4);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 15U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 4);
    for (unsigned i = 0U; i < 4U; ++i) {
        TEST_ASSERT_EQ_INT(fake_tim3.compare[i], 0U);
        TEST_ASSERT_EQ_INT(fake_tim3.active_compare[i], 0U);
    }
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.SR & TIM_FLAG_UPDATE, 0U);

    /* 停止状态下写脉宽只改变预装载；启动先提交有效值，再使能通道输出。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1500U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CC1E, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 运行中写脉宽仍只改预装载；自然更新后才改变有效值，不重写 CCMR/PE。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1800U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1800U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1800U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 停止最后一路：关闭通道，写零预装载；此时无输出，允许 UG 立即提交零。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK); /* repeat stop */
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /*
     * 两路独立及更新事件影响：
     * CLEAR→RIGHT 预装载 2000，启动时提交；随后 LEFT 预装载 1200 并启动。
     * LEFT 启动只等待自然更新，不强制 UG，因此 RIGHT 的计数相位不被重置。
     */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH2, 2000U), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH2), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 0);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1200U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1200U);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 两个运行通道各有待更新值时，同一个自然事件分别提交，不提前提交。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1600U), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH2, 2200U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1200U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* BSP 层重复启动也幂等：不调用 HAL 的 BUSY 错误路径，不停止已运行通道。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);

    /*
     * RIGHT 运行中停止 LEFT：只清除 CC1E，CEN 仍由 RIGHT 保持；清零只写预装载，
     * 有效值暂留旧值但输出已禁用。禁止在这里触发全定时器 UG。
     */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 重复停止安全；另一路仍不受影响，依然不能触发 UG。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 不重新预设就重启：先等自然事件提交零，再使能，不能把旧 1600 输出。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 停止后预设新脉宽再启动：首周期有效值就是新值，旧值不能泄漏。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1300U), ERR_OK);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 等待自然更新有界；超时不启动目标通道，也不扰动正在运行的 RIGHT。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 900U), ERR_OK);
    fake_pwm_clear_calls();
    fake_pwm_block_updates = true;
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U); /* still disabled */
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_block_updates = false;
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 900U);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);

    /* 停止全部：最后一路提交零；CH3/CH4 从未被启动。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    for (unsigned i = 0U; i < 4U; ++i) {
        TEST_ASSERT_EQ_INT(fake_tim3.compare[i], 0U);
        TEST_ASSERT_EQ_INT(fake_tim3.active_compare[i], 0U);
    }
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 单通道 HAL 启动失败：只回退本通道；无活动输出时把预装载零提交为有效零。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH3, 1200U), ERR_OK);
    fake_pwm_fail_start = 2;
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH3), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 4U);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 4U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[2], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[2], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 全通道接口保留原有部分失败回退语义；不得在已有输出时使用 UG。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_Start(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 4); /* 上次 1 次 + 本次 3 次 */
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 7U);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 6); /* 上次 1 + 本次回退 1 + 全停 4 */
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 15U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_fail_start = -1;

    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_Start(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 4);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 15U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CCxE_MASK);
    for (unsigned i = 0U; i < 4U; ++i) { TEST_ASSERT_EQ_INT(fake_pwm_start_active[i], 0U); }
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse((Bsp_Pwm_Channel_e)-1, 0U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH_COUNT, 0U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH_COUNT), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel((Bsp_Pwm_Channel_e)-1), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_TryStartChannels(0U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_TryStartChannels(1UL << 4U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, HW_PWM_TIM_PERIOD + 1U),
                       ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH4, HW_PWM_TIM_PERIOD), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[3], HW_PWM_TIM_PERIOD);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[3], 0U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[3], HW_PWM_TIM_PERIOD);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /*
     * 真实 STM32F1 HAL 回归：
     * HAL_TIM_PWM_Stop 清除指定 CCxE 后调用 __HAL_TIM_DISABLE；该宏只有
     * CCER 的全部 CCxE/CCxNE 都为 0 时才清 CEN。以下同时断言 CNT 继续推进。
     */
    TEST_ASSERT_EQ_INT(FAKE_PWM_PERIOD_TICKS, HW_PWM_TIM_PERIOD + 1U);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1500U), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH2, 2000U), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH2), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 997U); /* 4000 counts - one 3003 UEV */
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[0], 1U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[1], 1U);

    /* 推进跨过两个3003计数自然更新并保留余数；停止LEFT不得扰动RIGHT相位。 */
    fake_pwm_clear_calls();
    fake_pwm_advance_ms(7U);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 1991U); /* 7997 counts - two 3003 UEVs */
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 2);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 1991U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[0], 0U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[1], 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U); /* disabled shadow */
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 停止 LEFT 后再次请求启动仍运行的 RIGHT：不进入等待，自然不超时。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH2), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 1991U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);

    /* RIGHT 在 LEFT 停止期间继续计数并自然更新；LEFT 的无效影子值随之清零。 */
    fake_pwm_clear_calls();
    fake_pwm_advance_ms(5U);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 985U); /* 1991 + 5000 - 2*3003 */
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    fake_pwm_advance_ms(8U);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 2979U); /* 985 + 8000 - 2*3003 */
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 4);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);

    /* 给停止的 LEFT 预设 1300 后重启：等待自然更新成功，RIGHT 宽度不变。 */
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1300U), ERR_OK);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 973U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[0], 1U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[1], 1U);

    /*
     * 单路启动失败且另一路活动：失败注入发生在 HAL Start 的 CCxE/CEN 置位前。
     * BSP 回退调用真实语义的 HAL Stop 只能撤销 LEFT，不得清 RIGHT 的 CEN。
     */
    TEST_ASSERT_EQ_INT(BSP_Pwm_StopChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1600U), ERR_OK);
    fake_pwm_clear_calls();
    fake_pwm_fail_start = 0;
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 970U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[0], 0U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[1], 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1600U); /* disabled shadow */
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_advance_ms(5U);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 2967U);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);

    /* 清除失败注入后重试：LEFT 成功使能；RIGHT 全程未停，宽度始终为 2000。 */
    fake_pwm_fail_start = -1;
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1, 1400U), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_StartChannel(BSP_PWM_CH1), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 961U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2000U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[0], 1U);
    TEST_ASSERT_EQ_INT(htim3.ChannelState[1], 1U);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    TEST_SUMMARY();
}
