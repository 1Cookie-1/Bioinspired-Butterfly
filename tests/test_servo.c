#include "test_framework.h"
#include "servo.h"
#include "bsp_pwm.h"
#include "hardware_config.h"
#include "tim.h"

int main(void)
{
    fake_pwm_reset();

    /* TIM3 未就绪：返回明确错误，不访问 HAL。 */
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);

    /* 模拟 MX_TIM3_Init 后的寄存器：预装载和有效值为 7000+i，通道未使能。 */
    fake_pwm_make_ready();
    for (unsigned i = 0U; i < 4U; ++i) {
        fake_tim3.compare[i] = 7000U + i;
        fake_tim3.active_compare[i] = 7000U + i;
    }
    fake_pwm_clear_calls();

    /* 未初始化：禁止启动和写脉宽；停止可在初始化前调用且只停指定通道。 */
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_RIGHT, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 7001U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 7001U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[2], 7002U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[2], 7002U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[3], 7003U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[3], 7003U);

    /* 初始化只停止 CH1/CH2，不启动任何通道，也不改写 CH3/CH4。 */
    for (unsigned i = 0U; i < 4U; ++i) {
        fake_tim3.compare[i] = 1500U + i;
        fake_tim3.active_compare[i] = 1500U + i;
    }
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    for (unsigned i = 0U; i < 2U; ++i) {
        TEST_ASSERT_EQ_INT(fake_tim3.compare[i], 0U);
        TEST_ASSERT_EQ_INT(fake_tim3.active_compare[i], 0U);
    }
    for (unsigned i = 2U; i < 4U; ++i) {
        TEST_ASSERT_EQ_INT(fake_tim3.compare[i], 1500U + i);
        TEST_ASSERT_EQ_INT(fake_tim3.active_compare[i], 1500U + i);
    }
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 映射、先写脉宽再启动、右路启动与左路独立。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1500U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 0U); /* right has no pulse yet */
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);

    /* 重复启动每路均为幂等成功：不调用 HAL、不回退、不清脉宽、不影响另一路。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);

    /* 运行中写脉宽只改各路的预装载；自然更新同时提交两路且不关通道。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1600U), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_RIGHT, 2200U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1500U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /*
     * 单路停止：RIGHT 运行中停止 LEFT，只撤销/清零 LEFT 的待用脉宽；
     * LEFT 输出已禁用，有效值要等自然更新才变为零，不能此时强制 UG。
     */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1600U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /*
     * RIGHT 没有被 HAL 的全局停表连带关闭：CEN=1 时 CNT 继续计数。
     * 再次启动已运行的 RIGHT 不等待、不超时，也不改变它的有效脉宽或 CNT。
     */
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 0U);
    fake_pwm_advance_ms(7U);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 7U * FAKE_PWM_TICKS_PER_MS);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2200U);

    /* 重复停止安全：仍只操作 LEFT，RIGHT 继续保持输出。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);

    /* 停止后未重新预设就重启：以零脉宽启动，不能复用旧有效值 1600。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);

    /* 运行中设新值，再由自然事件提交；停止后旧有效值（1350）留在影子寄存器。 */
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1350U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1350U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    fake_pwm_natural_update();
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1350U);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1350U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 停止后先设新值：启动前先提交 1400 到有效值，再使能；不输出旧 1350。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1400U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1350U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 先停 RIGHT，LEFT 保持运行；再停最后一路 LEFT，才可在全关时提交零值。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 2U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2200U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1400U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[2], 1502U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[2], 1502U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[3], 1503U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[3], 1503U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);

    /* 非法逻辑编号：不访问底层。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start((Servo_Id_e)-1), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_COUNT), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_Stop((Servo_Id_e)-1), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_COUNT), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs((Servo_Id_e)-1, 1500U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_COUNT, 1500U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_TryStartChannels(0U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_TryStartChannels(SERVO_CHANNELS_ALL | (1UL << 2U)),
                       ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);

    /* 脉宽边界仍仅按定时器比较窗口校验；只写预装载，不启动。 */
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 0U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, HW_PWM_TIM_PERIOD + 1U),
                       ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, UINT32_MAX), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, HW_PWM_TIM_PERIOD), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], HW_PWM_TIM_PERIOD);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);

    /*
     * 底层启动失败：错误向上传递，BSP 只回退并清零本次启动的通道；
     * Servo 不得将该路记为运行，下一次真正启动必须调用 HAL。
     */
    fake_tim3.compare[0] = 1234U;
    fake_tim3.active_compare[0] = 0U;
    fake_tim3.compare[1] = 2345U;
    fake_tim3.active_compare[1] = 0U;
    fake_pwm_clear_calls();
    fake_pwm_fail_start = 0;
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2345U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_fail_start = -1;
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1); /* not mistaken for already running */
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 0U);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_OK); /* reset Servo running state for next case */

    /*
     * 底层停止失败：错误向上传递，不误停另一路；Servo 保留该路运行状态，
     * 重试成功后才标记停止。RIGHT 运行期间仍禁止用 UG 改它的相位。
     */
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1111U), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_RIGHT, 2222U), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1111U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2222U);
    fake_pwm_clear_calls();
    fake_pwm_fail_stop = 0;
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1111U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2222U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_fail_stop = -1;
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2222U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);

    /* 重试停止成功后可再次启动 LEFT（未重新设脉宽，以零脉宽启动）。 */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2222U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);

    /*
     * 重新初始化时 RIGHT 停止失败：LEFT 已成功停止，RIGHT 仍启用；
     * 整体必须保持未初始化并禁止启动/设脉宽，即使 RIGHT 的运行状态仍为真。
     */
    fake_pwm_clear_calls();
    fake_pwm_fail_stop = 1;
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 2222U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_fail_stop = -1;
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);

    /* 初始化失败后停止仍可用，用来清理残留输出；它不解除未初始化状态。 */
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 0U);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 2);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER, 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[2], 1502U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[3], 1503U);

    /* 等待自然更新超时也从 BSP 传到 Servo；目标未启动，重试可成功。 */
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 800U), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_RIGHT, 900U), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    fake_pwm_clear_calls();
    fake_pwm_block_updates = true;
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_TIMEOUT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC1E);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 800U);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_block_updates = false;
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_RIGHT, 950U), ERR_OK);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[1], 950U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 950U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 800U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);

    /*
     * RIGHT 运行中，LEFT 启动失败：回退只撤销 LEFT，HAL Stop 不得清 CEN。
     * RIGHT 的 CCER/CNT/有效脉宽保持不变并可继续推进；Servo 不把 LEFT 记为运行。
     */
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 800U); /* disabled shadow */
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 950U);
    fake_pwm_advance_ms(5U);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 5U * FAKE_PWM_TICKS_PER_MS);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1300U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1300U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 800U);
    fake_pwm_clear_calls();
    fake_pwm_fail_start = 0;
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_forced_updates, 0);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 0U); /* natural UEV, not a timer disable */
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U); /* rollback cancels preload */
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 1300U); /* still disabled */
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 950U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    fake_pwm_advance_ms(6U);
    TEST_ASSERT_EQ_INT(fake_tim3.CNT, 6U * FAKE_PWM_TICKS_PER_MS);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_stops, 1);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK, TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 950U);

    /* 失败没有被误记为运行：解除注入后重试必须真正调用 HAL 成功使能 LEFT。 */
    fake_pwm_fail_start = -1;
    fake_pwm_clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_pwm_starts, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_natural_updates, 1);
    TEST_ASSERT_EQ_INT(fake_pwm_start_active[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.active_compare[1], 950U);
    TEST_ASSERT_EQ_INT(fake_tim3.CCER & TIM_CCER_CCxE_MASK,
                       TIM_CCER_CC1E | TIM_CCER_CC2E);
    TEST_ASSERT_EQ_INT(fake_tim3.CR1 & TIM_CR1_CEN, TIM_CR1_CEN);

    /* 全程只触及 CH1/CH2，未启动或停止 CH3/CH4，也未在活动输出时强制 UG。 */
    TEST_ASSERT_EQ_INT(fake_pwm_ever_start_mask & ~3U, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_ever_stop_mask & ~3U, 0U);
    TEST_ASSERT_EQ_INT(fake_pwm_ever_stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_pwm_updates_while_enabled, 0);
    TEST_SUMMARY();
}
