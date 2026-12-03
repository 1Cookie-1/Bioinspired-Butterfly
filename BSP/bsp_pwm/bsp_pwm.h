#ifndef BUTTERFLY_BSP_PWM_H
#define BUTTERFLY_BSP_PWM_H

#include "error_code.h"

/** 关闭当前配置的 TIM3 四路 PWM 并清零比较值。
 * 可重复调用；外设时钟未开启时无需操作。返回关闭结果。
 * 仅保证软件关闭 PWM；外部驱动的物理安全状态仍须硬件验证。
 * 第一阶段不提供 PWM 启动接口，也不认定 TIM3 用于舵机。
 */
ErrorCode_t Bsp_Pwm_DisableAll(void);

#endif
