/**
 * @file    servo.h
 * @brief   逻辑舵机接口：将左右舵机映射到 TIM3 PWM 通道。
 *
 * 当前工程映射（尚未经过实物验证）：
 *   SERVO_ID_LEFT  -> BSP_PWM_CH1（PA6 / TIM3_CH1）
 *   SERVO_ID_RIGHT -> BSP_PWM_CH2（PA7 / TIM3_CH2）
 *
 * @warning 本模块不实现角度映射、摆动或飞行逻辑，也不决定舵机允许的
 *          脉宽范围。Servo_SetPulseUs 仅校验定时器比较值窗口；商品页的
 *          500–2500 µs、180° 等信息不是正式数据手册，不能作为本模块的
 *          参数约束或角度换算依据。
 *
 * @note    初始化前提：TIM3 已由 CubeMX 初始化且 BSP PWM 已就绪
 *          （App_Init 中 BSP_Pwm_Init 之后调用 Servo_Init）。初始化只准备接口
 *          并停止左右通道，不自动启动舵机；实际启动仍需显式调用 Servo_Start。
 */
#ifndef SERVO_H
#define SERVO_H

#include "error_code.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 逻辑舵机编号 */
typedef enum {
    SERVO_ID_LEFT = 0,
    SERVO_ID_RIGHT = 1,
    SERVO_ID_COUNT = 2
} Servo_Id_e;

#define SERVO_CHANNEL_MASK(id) (1UL << (unsigned)(id))
#define SERVO_CHANNELS_ALL     ((1UL << (unsigned)SERVO_ID_COUNT) - 1UL)

/**
 * @brief  初始化舵机模块并确保左右舵机通道处于停止状态。
 *         只调用两个舵机通道的单通道停止接口，不启动任何通道，也不操作
 *         CH3/CH4 的启停状态。
 * @return ERR_OK 成功；否则返回第一个底层错误
 *         （ERR_INVALID_STATE 表示 TIM3 未就绪，ERR_HW_FAULT 表示停止失败）。
 *         失败时模块保持未初始化，必须重新初始化成功后才能启动或设置脉宽。
 *         某一路停止失败时保留该路原有运行状态，但整体仍未初始化，启动被禁止。
 *         成功时左右两路均记为未运行，不会自动启动。
 * @note   重复调用会重新停止左右通道，不属于实时控制路径。
 */
ErrorCode_e Servo_Init(void);

/**
 * @brief  启动指定逻辑舵机对应的 PWM 通道。
 *         每路独立记录运行状态。对已经运行的同一路再次启动直接返回 ERR_OK，
 *         不访问 BSP、不改变脉宽、不关闭输出；另一路状态不受影响。
 * @return ERR_OK 成功；ERR_INVALID_PARAM 编号非法；
 *         ERR_INVALID_STATE 模块未初始化或 TIM3 未就绪；
 *         ERR_HW_FAULT 底层启动失败（BSP 已回退并清零该通道）；
 *         ERR_TIMEOUT 等待 TIM3 自然更新事件超时，该路保持未运行。
 * @note   只操作该舵机自己的通道，不设置脉宽。可先调用 Servo_SetPulseUs
 *         预设脉宽，BSP 会在通道使能前提交该值；停止会撤销脉宽，重新启动
 *         时未重新预设则从零脉宽开始，不会恢复停止前的有效值。
 */
ErrorCode_e Servo_Start(Servo_Id_e servo);

/**
 * @brief  非阻塞地请求启动一组逻辑舵机；供执行管理层的主循环 Poll。
 *         掩码 bit 对应 Servo_Id_e；仅已初始化且掩码合法时调用 BSP 批量接口。
 * @return ERR_OK 请求通道已使能；ERR_BUSY 已登记/等待 TIM3 自然更新；
 *         ERR_TIMEOUT 等待超时；其他底层错误。仅确认成功的通道置运行状态。
 * @note   与 Servo_Start 一样不追踪有效目标，调用者必须先成功设置非零 CCR；
 *         执行管理层负责该前置条件。等待中每次以同一 mask 重试，不用忙等。
 */
ErrorCode_e Servo_TryStartChannels(uint32_t channel_mask);

/**
 * @brief  停止指定逻辑舵机对应的 PWM 通道，只调用单通道停止接口。
 * @return ERR_OK 成功；ERR_INVALID_PARAM 编号非法；否则返回底层停止错误。
 * @note   可在 Servo_Init 之前调用，重复调用安全且输出保持关闭。成功后将本路
 *          记为未运行；停止失败时保留原运行状态并返回错误，以便再次停止。
 *          BSP 会撤销或清零比较值，但软件返回值不能证明外部输出已安全关断。
 */
ErrorCode_e Servo_Stop(Servo_Id_e servo);

/**
 * @brief  设置指定舵机的 PWM 脉宽（微秒）。
 * @param  servo   逻辑舵机编号。
 * @param  pulse_us 脉宽。当前仅校验 1..HW_PWM_TIM_PERIOD（定时器比较值窗口）。
 * @return ERR_OK 成功；ERR_INVALID_PARAM 编号非法、脉宽为 0 或超出比较窗口；
 *         ERR_INVALID_STATE 模块未初始化或 TIM3 未就绪；其他底层错误。
 * @warning 当前 TIM3 计数分辨率为 1 µs，微秒值直接作为比较值。本接口不校验
 *          舵机实际支持的脉宽、PWM 频率、角度、方向或机械限位，这些参数
 *          必须等正式数据手册和实物验证后再增加约束。
 */
ErrorCode_e Servo_SetPulseUs(Servo_Id_e servo, uint32_t pulse_us);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_H */
