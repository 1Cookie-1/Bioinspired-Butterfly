/**
 * @file    actuator.c
 * @brief   通用执行器接口实现：静态注册表 + 分发。
 * @note    不依赖 HAL，可用于 PC 端单元测试；不使用动态内存。
 */
#include "actuator.h"
#include <stddef.h>

/* 按类型索引的驱动注册表，静态存储，未注册项为 NULL */
static const Actuator_Driver_t *s_drivers[ACTUATOR_TYPE_COUNT];

/** 校验类型并返回对应驱动指针；非法/未注册返回 NULL */
static const Actuator_Driver_t *driver_of(Actuator_Type_e type)
{
    if (type <= ACTUATOR_TYPE_NONE || type >= ACTUATOR_TYPE_COUNT) {
        return NULL;
    }
    return s_drivers[type];
}

ErrorCode_e Actuator_Register(Actuator_Type_e type, const Actuator_Driver_t *driver)
{
    if (type <= ACTUATOR_TYPE_NONE || type >= ACTUATOR_TYPE_COUNT) {
        return ERR_INVALID_PARAM;
    }
    if (driver == NULL) {
        return ERR_NULL_PTR;
    }
    s_drivers[type] = driver;
    return ERR_OK;
}

ErrorCode_e Actuator_Init(Actuator_Type_e type, void *cfg)
{
    const Actuator_Driver_t *d = driver_of(type);
    if (d == NULL) {
        return ERR_NOT_FOUND;
    }
    if (d->init == NULL) {
        return ERR_NOT_SUPPORTED;
    }
    return d->init(cfg);
}

ErrorCode_e Actuator_Enable(Actuator_Type_e type)
{
    const Actuator_Driver_t *d = driver_of(type);
    if (d == NULL) {
        return ERR_NOT_FOUND;
    }
    if (d->enable == NULL) {
        return ERR_NOT_SUPPORTED;
    }
    return d->enable();
}

ErrorCode_e Actuator_Stop(Actuator_Type_e type)
{
    const Actuator_Driver_t *d = driver_of(type);
    if (d == NULL) {
        return ERR_NOT_FOUND;
    }
    if (d->stop == NULL) {
        return ERR_NOT_SUPPORTED;
    }
    return d->stop();
}

ErrorCode_e Actuator_SetTarget(Actuator_Type_e type, int32_t target)
{
    const Actuator_Driver_t *d = driver_of(type);
    if (d == NULL) {
        return ERR_NOT_FOUND;
    }
    if (d->set_target == NULL) {
        return ERR_NOT_SUPPORTED;
    }
    return d->set_target(target);
}
