/**
 * @file    bsp_pwm.h
 * @brief   PWM 板级接口：封装 TIM3 四通道 PWM。
 *          上层模块通过本接口操作 PWM，禁止直接调用 HAL_TIM_PWM_*。
 *
 * @warning 当前 TIM3 周期/预分频为 CubeMX 工程配置，并非最终舵机/执行器
 *          参数；具体脉宽与角度的映射在硬件确认后于上层模块实现。
 */
#ifndef BSP_PWM_H
#define BSP_PWM_H

#include "error_code.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** PWM 通道编号 */
typedef enum {
    BSP_PWM_CH1 = 0,
    BSP_PWM_CH2 = 1,
    BSP_PWM_CH3 = 2,
    BSP_PWM_CH4 = 3,
    BSP_PWM_CH_COUNT = 4
} Bsp_Pwm_Channel_e;

/**
 * @brief  初始化 PWM，并确保所有通道处于停止（安全关闭）状态。
 *         定时器配置已由 CubeMX MX_TIM3_Init 完成。
 * @return ERR_OK 成功；ERR_HW_FAULT 停止失败；ERR_INVALID_STATE TIM3 未就绪。
 */
ErrorCode_e BSP_Pwm_Init(void);

/**
 * @brief  启动指定 PWM 通道。
 * @return ERR_OK 成功；ERR_HW_FAULT 启动失败并尝试停止该通道；
 *         ERR_INVALID_PARAM 通道非法；ERR_INVALID_STATE TIM3 未就绪。
 */
ErrorCode_e BSP_Pwm_StartChannel(Bsp_Pwm_Channel_e channel);

/**
 * @brief  停止指定 PWM 通道并清零其比较值。
 * @return ERR_OK 成功；ERR_HW_FAULT 停止失败；ERR_INVALID_PARAM 通道非法；
 *         ERR_INVALID_STATE TIM3 未就绪。
 */
ErrorCode_e BSP_Pwm_StopChannel(Bsp_Pwm_Channel_e channel);

/**
 * @brief  启动所有 PWM 通道输出。
 * @return ERR_OK 成功；ERR_HW_FAULT 启动失败（尝试全部停止）；ERR_INVALID_STATE 未就绪。
 */
ErrorCode_e BSP_Pwm_Start(void);

/**
 * @brief  停止所有 PWM 通道输出（执行器安全关闭）。
 * @return ERR_OK 成功；ERR_HW_FAULT 停止失败（继续关闭其余通道并全部清零）；
 *         ERR_INVALID_STATE TIM3 未就绪，不访问寄存器。
 */
ErrorCode_e BSP_Pwm_Stop(void);

/**
 * @brief  设置某通道的比较值（脉宽，单位：定时器计数）。
 * @param  channel 通道。
 * @param  pulse   比较值（0 ~ 周期值，见 hardware_config.h）。
 * @return ERR_OK 成功；ERR_INVALID_PARAM 参数非法；ERR_INVALID_STATE TIM3 未就绪。
 */
ErrorCode_e BSP_Pwm_SetPulse(Bsp_Pwm_Channel_e channel, uint32_t pulse);

#ifdef __cplusplus
}
#endif

#endif /* BSP_PWM_H */
