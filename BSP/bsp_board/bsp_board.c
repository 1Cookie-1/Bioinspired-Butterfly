#include "bsp_board.h"

#include "bsp_pwm.h"
#include "hardware_config.h"
#include "gpio.h"
#include "i2c.h"
#include "tim.h"
#include "usart.h"

/* CubeMX main.c 中已有的时钟配置函数，保持生成文件不变。 */
void SystemClock_Config(void);

#if !defined(STM32F103xB)
#error "This board requires the STM32F103xB device definition."
#endif
_Static_assert(HSE_VALUE == HARDWARE_CURRENT_HSE_HZ,
               "Review hardware_config.h after changing the CubeMX HSE value.");

ErrorCode_t Bsp_Board_Init(void)
{
    if (HAL_Init() != HAL_OK) {
        return ERROR_HARDWARE;
    }
    SystemClock_Config();
    MX_GPIO_Init();
    MX_I2C1_Init();
    MX_TIM3_Init();

    ErrorCode_t result = Bsp_Pwm_DisableAll();
    if (result != ERROR_NONE) {
        return result;
    }
    MX_USART1_UART_Init();
    return ERROR_NONE;
}

void Bsp_Board_Idle(void)
{
    __WFI();
}
