/**
 * @file    bsp_board.c
 * @brief   板级初始化实现：复用 CubeMX 生成的时钟与外设初始化函数。
 *          通过 --wrap=main 机制，本文件在不修改 Core/Src/main.c 的前提下
 *          完成与 CubeMX main() 相同的底层初始化顺序。
 */
#include "bsp_board.h"

#include "bsp_pwm.h"
#include "hardware_config.h"
#include "gpio.h"
#include "i2c.h"
#include "tim.h"
#include "usart.h"

/* CubeMX main.c 中已有的系统时钟配置函数 */
void SystemClock_Config(void);

#if !defined(STM32F103xB)
#error "This board requires the STM32F103xB device definition."
#endif

/* 确保 Config/hardware_config.h 与 CubeMX HAL 的 HSE 配置一致 */
_Static_assert(HSE_VALUE == HW_HSE_VALUE_HZ,
               "Review hardware_config.h after changing the CubeMX HSE value.");

ErrorCode_e Bsp_Board_Init(void)
{
    if (HAL_Init() != HAL_OK) {
        return ERR_HW_FAULT;
    }
    SystemClock_Config();
    MX_GPIO_Init();
    MX_I2C1_Init();
    MX_TIM3_Init();
    /* TIM3 就绪后立即停止；后续外设初始化失败也不应留下活动输出。 */
    ErrorCode_e result = BSP_Pwm_Stop();
    if (result != ERR_OK) { return result; }
    MX_USART1_UART_Init();

    /* 安全：确保全部 PWM 通道处于停止状态 */
    return ERR_OK;
}

void Bsp_Board_Idle(void)
{
    __WFI();
}
