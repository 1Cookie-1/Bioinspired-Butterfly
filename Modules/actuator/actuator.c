#include "actuator.h"

static ErrorCode_t Actuator_Fail(Actuator_t *actuator, ErrorCode_t error)
{
    actuator->state = ACTUATOR_FAULT;
    (void)actuator->ops->stop(actuator->context);
    return error;
}

ErrorCode_t Actuator_Init(Actuator_t *actuator, const ActuatorOps_t *ops, void *context)
{
    if (actuator == NULL || ops == NULL || ops->init == NULL ||
        ops->enable == NULL || ops->stop == NULL || ops->set_target == NULL) {
        return ERROR_INVALID_ARGUMENT;
    }
    if (actuator->ops != NULL || actuator->state != ACTUATOR_UNINITIALIZED) {
        return ERROR_INVALID_STATE;
    }
    actuator->ops = ops;
    actuator->context = context;
    ErrorCode_t result = ops->init(context);
    if (result != ERROR_NONE) {
        return Actuator_Fail(actuator, result);
    }
    result = ops->stop(context);
    if (result != ERROR_NONE) {
        actuator->state = ACTUATOR_FAULT;
        return result;
    }
    actuator->state = ACTUATOR_DISABLED;
    return ERROR_NONE;
}

ErrorCode_t Actuator_Enable(Actuator_t *actuator, bool authorized)
{
    if (actuator == NULL) {
        return ERROR_INVALID_ARGUMENT;
    }
    if (actuator->ops == NULL || actuator->state != ACTUATOR_DISABLED) {
        return ERROR_INVALID_STATE;
    }
    if (!authorized) {
        return ERROR_NOT_READY;
    }
    ErrorCode_t result = actuator->ops->enable(actuator->context);
    if (result != ERROR_NONE) {
        return Actuator_Fail(actuator, result);
    }
    actuator->state = ACTUATOR_ENABLED;
    return ERROR_NONE;
}

ErrorCode_t Actuator_Stop(Actuator_t *actuator)
{
    if (actuator == NULL) {
        return ERROR_INVALID_ARGUMENT;
    }
    if (actuator->ops == NULL) {
        return ERROR_INVALID_STATE;
    }
    ErrorCode_t result = actuator->ops->stop(actuator->context);
    if (result != ERROR_NONE) {
        actuator->state = ACTUATOR_FAULT;
    } else if (actuator->state != ACTUATOR_FAULT) {
        actuator->state = ACTUATOR_DISABLED;
    }
    return result;
}

ErrorCode_t Actuator_SetTarget(Actuator_t *actuator, const void *target, size_t size)
{
    if (actuator == NULL || target == NULL || size == 0U) {
        return ERROR_INVALID_ARGUMENT;
    }
    if (actuator->ops == NULL || actuator->state != ACTUATOR_ENABLED) {
        return ERROR_INVALID_STATE;
    }
    ErrorCode_t result = actuator->ops->set_target(actuator->context, target, size);
    if (result != ERROR_NONE) {
        return Actuator_Fail(actuator, result);
    }
    return ERROR_NONE;
}
