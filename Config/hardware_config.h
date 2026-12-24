/**
 * @file    hardware_config.h
 * @brief   硬件资源集中管理。
 *          将当前 CubeMX 工程中的引脚与外设参数集中于此，
 *          便于上层（BSP）统一引用，避免散落各处。
 *
 * @note    以下内容已依据 STM32F103C8T6 核心板原理图确认：
 *          - HSE 8 MHz 晶振连接 OSC_IN/OSC_OUT（PD0/PD1）；
 *          - LSE 32.768 kHz 晶振连接 PC14/PC15（本工程未启用 RTC，故不配置 LSE）；
 *          - 板载 LED 位于 PC13，低电平点亮；
 *          - SWD：PA13(SWDIO)/PA14(SWCLK)；
 *          - USB：PA11(D-)/PA12(D+)（本工程未启用 USB）；
 *          - SW1 为 NRST 复位按键，不作为普通 GPIO；
 *          - USART1(PA9/PA10)、I2C1(PB6/PB7)、TIM3(PA6/PA7/PB0/PB1)、PA15、PB15
 *            仅引出至排针，不代表已连接传感器/执行器/外设。
 *          无硬件依据且无软件功能需求的外设不在本文件与 CubeMX 中启用。
 */
#ifndef HARDWARE_CONFIG_H
#define HARDWARE_CONFIG_H

#include "stm32f1xx_hal.h"

/* ============================================================
 * 时钟
 * CubeMX 配置：外部 HSE = 8 MHz，PLL ×9 -> SYSCLK 72 MHz。
 * ============================================================ */
#define HW_HSE_VALUE_HZ     (8000000U)

/* ============================================================
 * LED（状态指示灯）
 * 板载 LED：PC13，低电平点亮（已按原理图确认）。
 * ============================================================ */
#define HW_LED_PORT         GPIOC
#define HW_LED_PIN          GPIO_PIN_13
/** 点亮 LED 时写入的电平（低电平有效） */
#define HW_LED_ON_LEVEL     GPIO_PIN_RESET

/* ============================================================
 * TIM3 PWM（四通道，供后续执行器/舵机使用）
 * PA6=CH1, PA7=CH2, PB0=CH3, PB1=CH4。
 * 候选周期 ARR=3002（每周期3003计数）/ 预分频71：名义333Hz。
 * 333Hz来源为PTK 7465 MG第三方候选资料，仍需准确版本厂家资料和实物波形确认；
 * 不是已验证的舵机机械安全参数。
 * ============================================================ */
#define HW_PWM_TIM_PERIOD       (3002U)
#define HW_PWM_TIM_PRESCALER    (71U)
#define HW_PWM_CHANNEL_COUNT    (4U)
/* TIM3 定时器时钟（当前工程配置，尚未实物验证）。 */
#define HW_PWM_TIM_CLOCK_HZ     (72000000U)
/* 每个计数对应的微秒数，由 PSC 与 TIM3 时钟推导；当前为 1 µs。 */
#define HW_PWM_TIM_TICK_US      (((HW_PWM_TIM_PRESCALER + 1U) * 1000000U) / HW_PWM_TIM_CLOCK_HZ)

#endif /* HARDWARE_CONFIG_H */
