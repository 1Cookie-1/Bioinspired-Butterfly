#include "test_framework.h"
#include "servo.h"
#include "bsp_pwm.h"
#include "hardware_config.h"
#include "tim.h"

TIM_TypeDef fake_tim3;
TIM_HandleTypeDef htim3;
bool fake_clock_enabled;

static int starts, stops;
static unsigned start_mask, stop_mask;
static unsigned ever_start_mask, ever_stop_mask;
static int fail_start = -1, fail_stop = -1;

HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *handle, uint32_t channel)
{
    TEST_ASSERT(handle == &htim3);
    ++starts;
    start_mask |= 1U << (channel / 4U);
    ever_start_mask |= 1U << (channel / 4U);
    return (int)(channel / 4U) == fail_start ? HAL_ERROR : HAL_OK;
}

HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *handle, uint32_t channel)
{
    TEST_ASSERT(handle == &htim3);
    ++stops;
    stop_mask |= 1U << (channel / 4U);
    ever_stop_mask |= 1U << (channel / 4U);
    return (int)(channel / 4U) == fail_stop ? HAL_ERROR : HAL_OK;
}

static void clear_calls(void)
{
    starts = stops = 0;
    start_mask = stop_mask = 0U;
}

int main(void)
{
    /* TIM3 未就绪：返回明确错误，不访问 HAL。 */
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(starts, 0);
    TEST_ASSERT_EQ_INT(stops, 0);

    htim3.Instance = TIM3;
    fake_clock_enabled = true;
    for (unsigned i = 0U; i < 4U; ++i) { fake_tim3.compare[i] = 7000U + i; }

    /* 未初始化：禁止启动和设置脉宽；停止可在初始化前调用且只停指定通道。 */
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_RIGHT, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(starts, 0);
    TEST_ASSERT_EQ_INT(stops, 0);
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(stops, 1);
    TEST_ASSERT_EQ_INT(stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 7001U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[2], 7002U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[3], 7003U);

    /* 初始化只停止 CH1/CH2，不启动任何通道，也不改写 CH3/CH4。 */
    for (unsigned i = 0U; i < 4U; ++i) { fake_tim3.compare[i] = 1500U + i; }
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(starts, 0);
    TEST_ASSERT_EQ_INT(stops, 2);
    TEST_ASSERT_EQ_INT(stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[2], 1502U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[3], 1503U);

    /* 映射与独立性：LEFT→CH1，RIGHT→CH2；启动、设置、停止互不干扰。 */
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(starts, 1);
    TEST_ASSERT_EQ_INT(start_mask, 1U);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(starts, 2);
    TEST_ASSERT_EQ_INT(start_mask, 3U);
    TEST_ASSERT_EQ_INT(stops, 0);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1500U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1500U);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_RIGHT, 2500U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2500U);
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_OK);
    TEST_ASSERT_EQ_INT(stops, 1);
    TEST_ASSERT_EQ_INT(stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2500U);
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_RIGHT), ERR_OK);
    TEST_ASSERT_EQ_INT(stops, 2);
    TEST_ASSERT_EQ_INT(stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);

    /* 非法逻辑编号：不访问底层。 */
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start((Servo_Id_e)-1), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_COUNT), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_Stop((Servo_Id_e)-1), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_COUNT), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs((Servo_Id_e)-1, 1500U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_COUNT, 1500U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(starts, 0);
    TEST_ASSERT_EQ_INT(stops, 0);

    /* 脉宽边界：仅按定时器比较窗口 1..HW_PWM_TIM_PERIOD 校验。 */
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 0U), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, HW_PWM_TIM_PERIOD + 1U),
                       ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, UINT32_MAX), ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1U), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 1U);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, HW_PWM_TIM_PERIOD), ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], HW_PWM_TIM_PERIOD);
    TEST_ASSERT_EQ_INT(starts, 0);
    TEST_ASSERT_EQ_INT(stops, 0);

    /* 底层启动失败：错误向上传递，BSP 只回退并清零本次启动的通道。 */
    fake_tim3.compare[0] = 1234U;
    fake_tim3.compare[1] = 2345U;
    clear_calls();
    fail_start = 0;
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(starts, 1);
    TEST_ASSERT_EQ_INT(start_mask, 1U);
    TEST_ASSERT_EQ_INT(stops, 1);
    TEST_ASSERT_EQ_INT(stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2345U);
    fail_start = -1;

    /* 底层停止失败：错误向上传递，不误停另一通道。 */
    fake_tim3.compare[0] = 1111U;
    fake_tim3.compare[1] = 2222U;
    clear_calls();
    fail_stop = 0;
    TEST_ASSERT_EQ_INT(Servo_Stop(SERVO_ID_LEFT), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(stops, 1);
    TEST_ASSERT_EQ_INT(stop_mask, 1U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 2222U);
    fail_stop = -1;

    /* 重新初始化失败后必须保持未初始化，且仍尝试两个舵机通道。 */
    fail_stop = 1;
    fake_tim3.compare[0] = 1111U;
    fake_tim3.compare[1] = 2222U;
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(stops, 2);
    TEST_ASSERT_EQ_INT(stop_mask, 3U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[0], 0U);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[1], 0U);
    fail_stop = -1;
    clear_calls();
    TEST_ASSERT_EQ_INT(Servo_Start(SERVO_ID_LEFT), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(Servo_SetPulseUs(SERVO_ID_LEFT, 1500U), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(starts, 0);
    TEST_ASSERT_EQ_INT(stops, 0);

    TEST_ASSERT_EQ_INT(Servo_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(starts, 0);

    /* 全程只触及 CH1/CH2，未启动或停止 CH3/CH4。 */
    TEST_ASSERT_EQ_INT(ever_start_mask & ~3U, 0U);
    TEST_ASSERT_EQ_INT(ever_stop_mask, 3U);
    TEST_SUMMARY();
}
