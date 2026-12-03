/**
 * @file    actuator.h
 * @brief   通用执行器接口。
 *          统一执行器的初始化、使能、停止与目标值设置。
 *          具体执行器（电机/舵机等）通过 Actuator_Register 注册驱动，
 *          上层只面向 Actuator_Type_e 操作，不关心具体硬件。
 *
 * @note    本模块为纯逻辑（不依赖 HAL），可用于 PC 端单元测试。
 *          当前阶段仅建立接口与分发逻辑，尚未注册任何具体驱动。
 */
#ifndef ACTUATOR_H
#define ACTUATOR_H

#include "error_code.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 执行器类型（具体硬件待确认，此处仅预留枚举） */
typedef enum {
    ACTUATOR_TYPE_NONE  = 0,
    ACTUATOR_TYPE_MOTOR = 1,   /**< 电机（驱动方式待确认） */
    ACTUATOR_TYPE_SERVO = 2,   /**< 舵机（型号/行程待确认） */
    ACTUATOR_TYPE_COUNT = 3
} Actuator_Type_e;

/**
 * @brief 执行器驱动接口（由具体驱动实现）。
 */
typedef struct {
    /** 初始化 */
    ErrorCode_e (*init)(void *cfg);
    /** 使能（允许输出） */
    ErrorCode_e (*enable)(void);
    /** 停止（安全关闭输出） */
    ErrorCode_e (*stop)(void);
    /** 设置目标值；target 的具体含义由驱动定义 */
    ErrorCode_e (*set_target)(int32_t target);
} Actuator_Driver_t;

/**
 * @brief  注册某类型执行器的驱动实现。
 * @param  type   执行器类型。
 * @param  driver 驱动接口指针。
 * @return ERR_OK 成功；ERR_INVALID_PARAM 类型非法；ERR_NULL_PTR 驱动为空。
 */
ErrorCode_e Actuator_Register(Actuator_Type_e type, const Actuator_Driver_t *driver);

/**
 * @brief  初始化指定类型的执行器。
 * @param  type 执行器类型。
 * @param  cfg  驱动自定义配置（可为 NULL）。
 * @return 错误码；未注册返回 ERR_NOT_FOUND，驱动未实现返回 ERR_NOT_SUPPORTED。
 */
ErrorCode_e Actuator_Init(Actuator_Type_e type, void *cfg);

/** @brief 使能指定类型执行器。 */
ErrorCode_e Actuator_Enable(Actuator_Type_e type);

/** @brief 停止指定类型执行器。 */
ErrorCode_e Actuator_Stop(Actuator_Type_e type);

/** @brief 设置指定类型执行器的目标值。 */
ErrorCode_e Actuator_SetTarget(Actuator_Type_e type, int32_t target);

#ifdef __cplusplus
}
#endif

#endif /* ACTUATOR_H */
