#ifndef BUTTERFLY_ACTUATOR_H
#define BUTTERFLY_ACTUATOR_H

#include "common_types.h"
#include "error_code.h"

/* 由未来的具体驱动实现。init 必须保持输出关闭，stop 必须可重复调用，
 * 且即使 init 部分失败也能调用。所有回调为同步、非阻塞接口；
 * 不得保存 target 指针，驱动必须经 BSP 访问硬件，不得直接调用 HAL。
 */
typedef struct {
    ErrorCode_t (*init)(void *context);
    ErrorCode_t (*enable)(void *context);
    ErrorCode_t (*stop)(void *context);
    ErrorCode_t (*set_target)(void *context, const void *target, size_t size);
} ActuatorOps_t;

typedef enum {
    ACTUATOR_UNINITIALIZED = 0,
    ACTUATOR_DISABLED,
    ACTUATOR_ENABLED,
    ACTUATOR_FAULT
} ActuatorState_t;

typedef struct {
    const ActuatorOps_t *ops;
    void *context;
    ActuatorState_t state;
} Actuator_t;

/** 绑定并初始化通用执行器，随后调用 stop 保持关闭，返回驱动结果。
 * actuator 必须零初始化；ops/context 由调用者持有且需覆盖执行器生命周期。
 * 不允许重复绑定；回调失败锁存 FAULT，当前仅支持复位后恢复。
 */
ErrorCode_t Actuator_Init(Actuator_t *actuator, const ActuatorOps_t *ops, void *context);

/** 仅在 DISABLED 且明确 authorized=true 时调用驱动使能，返回结果。 */
ErrorCode_t Actuator_Enable(Actuator_t *actuator, bool authorized);

/** 重复停止或故障后仍尝试 stop；成功停止不会清除已锁存的 FAULT。 */
ErrorCode_t Actuator_Stop(Actuator_t *actuator);

/** 仅在 ENABLED 状态同步传递非空目标数据，返回驱动结果。
 * target 的结构、单位、长度、范围由具体驱动契约定义，本层不假定角度或转速。
 */
ErrorCode_t Actuator_SetTarget(Actuator_t *actuator, const void *target, size_t size);

#endif
