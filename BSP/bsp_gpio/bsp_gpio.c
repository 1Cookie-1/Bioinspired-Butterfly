/**
 * @file    bsp_gpio.c
 * @brief   GPIO 板级接口实现：封装 HAL GPIO 操作。
 */
#include "bsp_gpio.h"
#include "hardware_config.h"

/** 熄灭 LED 时写入的电平（与点亮电平相反） */
#define HW_LED_OFF_LEVEL \
    ((HW_LED_ON_LEVEL == GPIO_PIN_SET) ? GPIO_PIN_RESET : GPIO_PIN_SET)

ErrorCode_e BSP_Gpio_Init(void)
{
    /* 引脚时钟与模式已由 CubeMX MX_GPIO_Init 完成；此处确保 LED 初始熄灭 */
    BSP_Led_Off();
    return ERR_OK;
}

void BSP_Led_On(void)
{
    HAL_GPIO_WritePin(HW_LED_PORT, HW_LED_PIN, HW_LED_ON_LEVEL);
}

void BSP_Led_Off(void)
{
    HAL_GPIO_WritePin(HW_LED_PORT, HW_LED_PIN, HW_LED_OFF_LEVEL);
}

void BSP_Led_Toggle(void)
{
    HAL_GPIO_TogglePin(HW_LED_PORT, HW_LED_PIN);
}

bool BSP_Key_IsPressed(void)
{
    return (HAL_GPIO_ReadPin(HW_KEY_PORT, HW_KEY_PIN) == HW_KEY_PRESS_LEVEL);
}
