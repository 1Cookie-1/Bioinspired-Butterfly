/** HAL-independent static driver registry with explicit enable interlocks. */
#include "actuator.h"
#include <stdbool.h>
#include <stddef.h>

static Actuator_Driver_t s_drivers[ACTUATOR_TYPE_COUNT];
static bool s_registered[ACTUATOR_TYPE_COUNT];
static bool s_initialized[ACTUATOR_TYPE_COUNT];
static bool s_enabled[ACTUATOR_TYPE_COUNT];
static bool s_authorized;
static ErrorCode_e s_fault;

static bool valid_type(Actuator_Type_e type)
{
    return type > ACTUATOR_TYPE_NONE && type < ACTUATOR_TYPE_COUNT;
}

ErrorCode_e Actuator_Register(Actuator_Type_e type, const Actuator_Driver_t *driver)
{
    if (!valid_type(type)) { return ERR_INVALID_PARAM; }
    if (driver == NULL) { return ERR_NULL_PTR; }
    if (s_fault != ERR_OK) { return ERR_INVALID_STATE; }
    if (s_registered[type]) { return ERR_BUSY; }
    s_drivers[type] = *driver; /* caller's descriptor may be stack allocated */
    s_registered[type] = true;
    return ERR_OK;
}

ErrorCode_e Actuator_SetEnableAuthorized(bool authorized)
{
    if (s_fault != ERR_OK) { return ERR_INVALID_STATE; }
    s_authorized = authorized;
    if (!authorized) {
        ErrorCode_e first = ERR_OK;
        for (unsigned i = 1U; i < ACTUATOR_TYPE_COUNT; ++i) {
            if (s_enabled[i]) {
                ErrorCode_e result = Actuator_Stop((Actuator_Type_e)i);
                if (first == ERR_OK) { first = result; }
            }
        }
        return first;
    }
    return ERR_OK;
}

ErrorCode_e Actuator_GetFault(void) { return s_fault; }

ErrorCode_e Actuator_LatchFault(ErrorCode_e reason)
{
    ErrorCode_e first = ERR_OK;
    s_authorized = false;
    if (s_fault == ERR_OK) { s_fault = (reason == ERR_OK) ? ERR_UNKNOWN : reason; }
    for (unsigned i = 1U; i < ACTUATOR_TYPE_COUNT; ++i) {
        ErrorCode_e result;
        s_enabled[i] = false;
        if (!s_registered[i]) { continue; }
        result = (s_drivers[i].stop != NULL) ? s_drivers[i].stop() : ERR_NOT_SUPPORTED;
        if (first == ERR_OK && result != ERR_OK) { first = result; }
    }
    return first;
}

ErrorCode_e Actuator_Init(Actuator_Type_e type, void *cfg)
{
    ErrorCode_e result;
    if (!valid_type(type)) { return ERR_INVALID_PARAM; }
    if (!s_registered[type]) { return ERR_NOT_FOUND; }
    if (s_drivers[type].init == NULL) { return ERR_NOT_SUPPORTED; }
    if (s_fault != ERR_OK) { return ERR_INVALID_STATE; }
    if (s_initialized[type]) { return ERR_INVALID_STATE; }
    result = s_drivers[type].init(cfg);
    if (result == ERR_OK) { s_initialized[type] = true; }
    else { (void)Actuator_LatchFault(result); }
    return result;
}

ErrorCode_e Actuator_Enable(Actuator_Type_e type)
{
    if (!valid_type(type)) { return ERR_INVALID_PARAM; }
    if (!s_registered[type]) { return ERR_NOT_FOUND; }
    if (s_drivers[type].enable == NULL || s_drivers[type].stop == NULL) {
        return ERR_NOT_SUPPORTED;
    }
    if (s_fault != ERR_OK || !s_authorized || !s_initialized[type]) {
        return ERR_INVALID_STATE;
    }
    if (s_enabled[type]) { return ERR_OK; }
    ErrorCode_e result = s_drivers[type].enable();
    if (result == ERR_OK) { s_enabled[type] = true; }
    else { (void)Actuator_LatchFault(result); }
    return result;
}

ErrorCode_e Actuator_Stop(Actuator_Type_e type)
{
    ErrorCode_e result;
    if (!valid_type(type)) { return ERR_INVALID_PARAM; }
    if (!s_registered[type]) { return ERR_NOT_FOUND; }
    if (s_drivers[type].stop == NULL) { return ERR_NOT_SUPPORTED; }
    s_enabled[type] = false;
    result = s_drivers[type].stop();
    if (result != ERR_OK) { (void)Actuator_LatchFault(result); }
    return result;
}

ErrorCode_e Actuator_SetTarget(Actuator_Type_e type, int32_t target)
{
    if (!valid_type(type)) { return ERR_INVALID_PARAM; }
    if (!s_registered[type]) { return ERR_NOT_FOUND; }
    if (s_drivers[type].set_target == NULL) { return ERR_NOT_SUPPORTED; }
    if (!s_authorized || !s_initialized[type] || !s_enabled[type] || s_fault != ERR_OK) {
        return ERR_INVALID_STATE;
    }
    ErrorCode_e result = s_drivers[type].set_target(target);
    if (result != ERR_OK) { (void)Actuator_LatchFault(result); }
    return result;
}
