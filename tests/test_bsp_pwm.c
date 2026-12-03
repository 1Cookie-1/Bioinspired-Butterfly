#include "test_framework.h"
#include "bsp_pwm.h"
#include "hardware_config.h"
#include "tim.h"

TIM_TypeDef fake_tim3;
TIM_HandleTypeDef htim3;
bool fake_clock_enabled;
static int starts, stops, fail_start=-1, fail_stop=-1;
static unsigned start_mask, stop_mask;
HAL_StatusTypeDef HAL_TIM_PWM_Start(TIM_HandleTypeDef *handle, uint32_t channel)
{
    TEST_ASSERT(handle == &htim3);
    ++starts; start_mask |= 1U<<(channel/4U);
    return (int)(channel/4U)==fail_start ? HAL_ERROR : HAL_OK;
}
HAL_StatusTypeDef HAL_TIM_PWM_Stop(TIM_HandleTypeDef *handle, uint32_t channel)
{
    TEST_ASSERT(handle == &htim3);
    ++stops; stop_mask |= 1U<<(channel/4U);
    return (int)(channel/4U)==fail_stop ? HAL_ERROR : HAL_OK;
}
int main(void)
{
    TEST_ASSERT_EQ_INT(BSP_Pwm_Init(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Start(), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1,1), ERR_INVALID_STATE);
    TEST_ASSERT_EQ_INT(stops,0);
    htim3.Instance=TIM3;
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_INVALID_STATE); /* clock still off */
    fake_clock_enabled=true;
    for (unsigned i=0;i<4U;++i) { fake_tim3.compare[i]=1500U; }
    fail_stop=0;
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(stops,4);
    TEST_ASSERT_EQ_INT(stop_mask,15U);
    for (unsigned i=0;i<4U;++i) { TEST_ASSERT_EQ_INT(fake_tim3.compare[i],0); }
    fail_stop=-1;
    TEST_ASSERT_EQ_INT(BSP_Pwm_Init(), ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(), ERR_OK); /* repeat stop */
    stops=starts=0; start_mask=stop_mask=0U; fail_start=2;
    TEST_ASSERT_EQ_INT(BSP_Pwm_Start(), ERR_HW_FAULT);
    TEST_ASSERT_EQ_INT(starts,3);
    TEST_ASSERT_EQ_INT(start_mask,7U);
    TEST_ASSERT_EQ_INT(stops,4);
    TEST_ASSERT_EQ_INT(stop_mask,15U); /* rollback also covers channels after failure */
    fail_start=-1;
    TEST_ASSERT_EQ_INT(BSP_Pwm_Start(),ERR_OK);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse((Bsp_Pwm_Channel_e)-1,0),ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH_COUNT,0),ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH1,HW_PWM_TIM_PERIOD+1U),ERR_INVALID_PARAM);
    TEST_ASSERT_EQ_INT(BSP_Pwm_SetPulse(BSP_PWM_CH4,HW_PWM_TIM_PERIOD),ERR_OK);
    TEST_ASSERT_EQ_INT(fake_tim3.compare[3],HW_PWM_TIM_PERIOD);
    TEST_ASSERT_EQ_INT(BSP_Pwm_Stop(),ERR_OK);
    TEST_SUMMARY();
}
