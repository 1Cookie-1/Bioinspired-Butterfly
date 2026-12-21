/**
 * @file    servo_control.h
 * @brief   双舵机指令执行管理层：安全检查、预设、非阻塞启动、停止与故障同步。
 *
 * App_Link 只把解析结果交给本层；本层是唯一把指令意图转换为 Servo 动作的
 * 位置。它不直接访问 HAL/PWM 寄存器，不解释手机文本，也不把 OK,PARSED
 * 当作硬件成功。左右两个显式通道独立管理，不注册到 Actuator 的同一个槽。
 */
#ifndef SERVO_CONTROL_H
#define SERVO_CONTROL_H

#include "command_parser.h"
#include "error_code.h"
#include "servo.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    SERVO_CONTROL_OFF = 0,          /**< 已知输出关闭；target_valid 决定能否 Start。 */
    SERVO_CONTROL_START_PENDING,    /**< 目标已预设，等待自然更新的非阻塞启动。 */
    SERVO_CONTROL_RUNNING,          /**< 输出已使能；目标仍是设定值，不是到位反馈。 */
    SERVO_CONTROL_FAULTED           /**< 硬件结果不完全可信；禁止运动动作。 */
} Servo_Control_State_e;

typedef struct {
    Servo_Control_State_e state;
    bool target_valid;
    uint32_t target_us;
} Servo_Control_Status_t;

/**
 * @brief  初始化两个逻辑通道；通过 Servo_Init 确认两路关闭并清管理器状态。
 *         失败锁存故障，两路状态均保守标记 FAULTED；成功清历史故障。
 */
ErrorCode_e ServoControl_Init(void);

/**
 * @brief  执行一个已解析的指令结果。只接受 OK 结果；P 永不访问舵机。
 *         L/R/B 先做安全范围检查、预设目标，再非阻塞启动；S 停止两路且
 *         不受安全范围是否配置限制。HAL_BUSY/等待属于非故障的 ERR_BUSY；
 *         其他执行失败锁存故障，尽最大努力停止两路后返回首个错误。
 */
ErrorCode_e ServoControl_Execute(const Command_ParseResult_t *command);

/**
 * @brief  为指定通道预设合法目标而不启动；已运行时只更新预装载。
 *         S 不受限制，未初始化/故障态返回 ERR_INVALID_STATE。启动 PENDING
 *         期间拒绝新命令并返回 ERR_BUSY，不改变硬件或故障状态。
 */
ErrorCode_e ServoControl_SetTarget(Servo_Id_e servo, uint32_t pulse_us);

/**
 * @brief  仅启动已成功预设目标的通道；目标无效时返回 ERR_INVALID_STATE。
 *         空闲/另一路运行均不忙等：不能立即启动时进入 START_PENDING 并返回
 *         ERR_BUSY，主循环须调用 ServoControl_Poll。
 */
ErrorCode_e ServoControl_Start(Servo_Id_e servo);

/**
 * @brief 停止指定通道；只取消本路 pending/目标/运行状态，保留其他通道的
 *        待启动请求。失败仍锁存故障并经全局清理取消所有 pending、停两路。
 */
ErrorCode_e ServoControl_Stop(Servo_Id_e servo);

/** @brief 停止左右两路并清等待/目标有效性；故障态仍可调用。 */
ErrorCode_e ServoControl_StopAll(void);

/**
 * @brief  主循环推进等待自然更新的通道启动事务。无等待/刚完成返回 ERR_OK，
 *         仍在等待返回 ERR_BUSY，超时或 HAL 失败则故障停机并返回非 OK。
 *         每次只检查硬件标志，不忙等；需由 App_Loop 每轮调用。
 */
ErrorCode_e ServoControl_Poll(void);

/**
 * @brief  App 故障边界调用：锁存原因并尽力通过 Servo_Stop 关闭两路。
 *         成功停止的通道才标 OFF，停止失败保持 FAULTED 并返回停止错误；
 *         故障锁存不会因此清除。未初始化时没有本层启动的输出，不访问定时器。
 */
ErrorCode_e ServoControl_HandleFault(ErrorCode_e reason);

/** @brief 返回首个锁存的管理层故障；ERR_OK 正常。 */
ErrorCode_e ServoControl_GetFault(void);

/** @brief 只读诊断：返回执行层当前待启动逻辑通道掩码，不改状态。 */
uint32_t ServoControl_GetPendingMask(void);

/** @brief 复制单路状态用于诊断/测试；不改变状态，空指针返回 ERR_INVALID_PARAM。 */
ErrorCode_e ServoControl_GetChannelStatus(Servo_Id_e servo,
                                           Servo_Control_Status_t *status);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_CONTROL_H */
