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

/** 通道位掩码：bit0=CH1，bit1=CH2，bit2=CH3，bit3=CH4。 */
#define BSP_PWM_CHANNEL_MASK(channel) (1UL << (unsigned)(channel))

/**
 * @brief  初始化 PWM，并确保所有通道处于停止（安全关闭）状态。
 *         定时器配置已由 CubeMX MX_TIM3_Init 完成。
 * @return ERR_OK 成功；ERR_HW_FAULT 停止失败；ERR_INVALID_STATE TIM3 未就绪。
 */
ErrorCode_e BSP_Pwm_Init(void);

/**
 * @brief  启动指定 PWM 通道。
 *         已经启动的通道直接返回成功，不重复写寄存器、不停止该通道。
 *         尚未启动时，先把该通道的 CCR 预装载值同步为有效值，再置位输出使能：
 *         四路均停止时由 BSP 在输出全关条件下提交；其他通道正在运行时只等待
 *         TIM3 的自然更新事件，不触发全局 UG，不改变其他通道的计数相位。
 * @return ERR_OK 成功或该通道已经运行；ERR_HW_FAULT 启动失败并尝试停止该通道；
 *         ERR_TIMEOUT 等待其他通道运行中的自然更新事件超时，未启动该通道；
 *         ERR_INVALID_PARAM 通道非法；ERR_INVALID_STATE TIM3 未就绪。
 * @note   在通道停止时设置的脉宽会在使能输出前生效；通道运行中设置的脉宽
 *         属于正常双缓冲更新，在之后的更新事件生效。仅限主循环上下文调用。
 */
ErrorCode_e BSP_Pwm_StartChannel(Bsp_Pwm_Channel_e channel);

/**
 * @brief  非阻塞地请求启动一组通道；供主循环反复 Poll，不等待自然更新。
 *         全部输出已关闭时，一次 UG 提交所有预装载值后使能请求通道。
 *         若有其他输出正在运行，只登记等待并立即返回 ERR_BUSY；下一次自然
 *         更新后再次调用才使能目标通道。等待期间必须以同一 mask 重试。
 * @param channel_mask 非零的 BSP_PWM_CHANNEL_MASK(channel) 位组合。
 * @return ERR_OK 请求通道都已使能；ERR_BUSY 已登记/仍在等待自然更新；
 *         ERR_TIMEOUT 自首次登记起超过两周期+1 ms，等待取消且目标未使能；
 *         ERR_HW_FAULT HAL 启动失败并已回退请求通道；ERR_INVALID_PARAM/
 *         ERR_INVALID_STATE。返回 ERR_BUSY 的调用立即返回、不忙等。
 * @note   同一时间只允许一个待处理批次；单路 Stop 只取消对应通道位，其他
 *         已 waiting 的位保留。停止最后活动后若无自然更新，下次 Try 在确认
 *         全部输出禁用且未超时后用 UG 提交并续启幸存通道。仅主循环调用；
 *         存在任何活动输出时绝不强制 UG。
 */
ErrorCode_e BSP_Pwm_TryStartChannels(uint32_t channel_mask);

/** @brief 只读诊断：返回当前异步启动等待掩码（BSP 通道位），不改状态。 */
uint32_t BSP_Pwm_GetPendingStartMask(void);

/**
 * @brief  停止指定 PWM 通道，并撤销其预装载与有效比较值。
 *         成功停掉最后一路活动输出时，在没有输出使能的前提下立即提交零值。
 *         其他通道仍运行时只写零预装载，并等待自然更新把零变为有效值；
 *         输出使能已经清除，重启前 BSP 会先同步预装载值，旧有效值不会输出。
 * @return ERR_OK 成功；ERR_HW_FAULT 停止失败；ERR_INVALID_PARAM 通道非法；
 *         ERR_INVALID_STATE TIM3 未就绪。
 * @note   重复停止安全；失败时只撤销预装载值，不假定通道已关闭。
 */
ErrorCode_e BSP_Pwm_StopChannel(Bsp_Pwm_Channel_e channel);

/**
 * @brief  启动所有 PWM 通道输出。
 *         从无活动输出开始；后续通道启动时可能等待自然更新，最坏每路约一个标称周期。
 * @return ERR_OK 成功；ERR_HW_FAULT 启动失败（含等待超时，尝试全部停止）；
 *         ERR_INVALID_STATE 未就绪。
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
 * @note   本函数只写预装载值：通道运行时在下一次更新事件生效；通道停止时
 *         保持为待提交值，由下一次成功启动在输出使能前提交。它不会立即改变
 *         正在输出的有效脉宽，也不会启动通道。
 */
ErrorCode_e BSP_Pwm_SetPulse(Bsp_Pwm_Channel_e channel, uint32_t pulse);

#ifdef __cplusplus
}
#endif

#endif /* BSP_PWM_H */
