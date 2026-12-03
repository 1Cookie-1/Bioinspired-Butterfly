/**
 * @file    bsp_gpio.h
 * @brief   GPIO 板级接口：LED 状态灯与按键。
 *          上层模块通过本接口操作 GPIO，禁止直接调用 HAL。
 */
#ifndef BSP_GPIO_H
#define BSP_GPIO_H

#include "error_code.h"
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  初始化 GPIO（LED 熄灭）。
 * @return 恒为 ERR_OK（引脚时钟与模式已由 CubeMX MX_GPIO_Init 完成）。
 */
ErrorCode_e BSP_Gpio_Init(void);

/** @brief 点亮 LED */
void BSP_Led_On(void);

/** @brief 熄灭 LED */
void BSP_Led_Off(void);

/** @brief 翻转 LED */
void BSP_Led_Toggle(void);

/**
 * @brief  读取按键是否按下。
 * @return true 按下，false 未按下（有效电平见 hardware_config.h，待确认）。
 */
bool BSP_Key_IsPressed(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_GPIO_H */
