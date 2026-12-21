/**
 * @file    servo_control.c
 * @brief   Two-channel servo command execution, safety gating and non-blocking starts.
 */
#include "servo_control.h"
#include "servo_safety_config.h"
#include "hardware_config.h"
#include <stddef.h>

#if SERVO_SAFETY_RANGE_ENABLED
_Static_assert(SERVO_SAFETY_MIN_PULSE_US > 0U,
               "Confirmed servo safety lower bound must be positive.");
_Static_assert(SERVO_SAFETY_MAX_PULSE_US >= SERVO_SAFETY_MIN_PULSE_US,
               "Confirmed servo safety range must not be inverted.");
_Static_assert(SERVO_SAFETY_MAX_PULSE_US <= HW_PWM_TIM_PERIOD,
               "Confirmed servo safety range exceeds the timer compare window.");
#endif

static bool s_initialized;
static ErrorCode_e s_fault;
static Servo_Control_Status_t s_channels[SERVO_ID_COUNT];
static uint32_t s_pending_mask;

static bool id_valid(Servo_Id_e servo)
{
    return (unsigned)servo < (unsigned)SERVO_ID_COUNT;
}

static ErrorCode_e normalize_error(ErrorCode_e result)
{
    return (result == ERR_OK) ? ERR_UNKNOWN : result;
}

static void latch_fault(ErrorCode_e reason)
{
    if (s_fault == ERR_OK) { s_fault = normalize_error(reason); }
}

static ErrorCode_e motion_policy_check(uint32_t pulse_us)
{
#if !SERVO_SAFETY_RANGE_ENABLED
    (void)pulse_us;
    return ERR_NOT_SUPPORTED;
#else
    if (pulse_us < SERVO_SAFETY_MIN_PULSE_US
        || pulse_us > SERVO_SAFETY_MAX_PULSE_US) {
        return ERR_INVALID_PARAM;
    }
    return ERR_OK;
#endif
}

static void clear_channel(Servo_Id_e servo)
{
    s_channels[servo].state = SERVO_CONTROL_OFF;
    s_channels[servo].target_valid = false;
    s_channels[servo].target_us = 0U;
}

/*
 * 尝试关闭两路，不因第一路失败而跳过第二路。停止成功才声明 OFF；
 * 失败的一路保持 FAULTED，不能把软件状态伪报为安全关闭。
 */
static ErrorCode_e stop_channels_now(void)
{
    ErrorCode_e first_error = ERR_OK;

    s_pending_mask = 0U;
    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        ErrorCode_e result = Servo_Stop((Servo_Id_e)i);
        if (result == ERR_OK) {
            clear_channel((Servo_Id_e)i);
        } else {
            s_channels[i].state = SERVO_CONTROL_FAULTED;
            s_channels[i].target_valid = false;
            s_channels[i].target_us = 0U;
            if (first_error == ERR_OK) { first_error = result; }
        }
    }
    if (first_error != ERR_OK) { latch_fault(first_error); }
    return first_error;
}

/* 硬件失败后先锁存原错误，再尽最大努力停两路；原错误不被停止结果覆盖。 */
static ErrorCode_e fatal_failure(ErrorCode_e reason)
{
    reason = normalize_error(reason);
    latch_fault(reason);
    (void)stop_channels_now();
    return reason;
}

ErrorCode_e ServoControl_Init(void)
{
    ErrorCode_e result;

    s_initialized = false;
    s_pending_mask = 0U;
    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        s_channels[i].state = SERVO_CONTROL_FAULTED;
        s_channels[i].target_valid = false;
        s_channels[i].target_us = 0U;
    }

    result = Servo_Init();
    if (result != ERR_OK) {
        latch_fault(result);
        return result;
    }
    s_fault = ERR_OK;
    s_initialized = true;
    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        clear_channel((Servo_Id_e)i);
    }
    return ERR_OK;
}

ErrorCode_e ServoControl_SetTarget(Servo_Id_e servo, uint32_t pulse_us)
{
    ErrorCode_e policy;
    ErrorCode_e result;

    if (!id_valid(servo)) { return ERR_INVALID_PARAM; }
    if (!s_initialized || s_fault != ERR_OK) { return ERR_INVALID_STATE; }
    policy = motion_policy_check(pulse_us);
    if (policy != ERR_OK) { return policy; }
    if (s_pending_mask != 0U) { return ERR_BUSY; }
    if (s_channels[servo].state == SERVO_CONTROL_FAULTED) {
        return ERR_INVALID_STATE;
    }

    /* SetPulseUs 只写预装载，不启动；成功后才把这路标记为有有效目标。 */
    result = Servo_SetPulseUs(servo, pulse_us);
    if (result != ERR_OK) { return fatal_failure(result); }
    s_channels[servo].target_valid = true;
    s_channels[servo].target_us = pulse_us;
    return ERR_OK;
}

ErrorCode_e ServoControl_Start(Servo_Id_e servo)
{
    if (!id_valid(servo)) { return ERR_INVALID_PARAM; }
    if (!s_initialized || s_fault != ERR_OK) { return ERR_INVALID_STATE; }
#if !SERVO_SAFETY_RANGE_ENABLED
    return ERR_NOT_SUPPORTED;
#else
    uint32_t mask;
    ErrorCode_e policy;
    ErrorCode_e result;

    if (s_channels[servo].state == SERVO_CONTROL_RUNNING) { return ERR_OK; }
    if (!s_channels[servo].target_valid) { return ERR_INVALID_STATE; }
    policy = motion_policy_check(s_channels[servo].target_us);
    if (policy != ERR_OK) { return policy; }
    if (s_pending_mask != 0U) { return ERR_BUSY; }

    mask = SERVO_CHANNEL_MASK(servo);
    result = Servo_TryStartChannels(mask);
    if (result == ERR_OK) {
        s_channels[servo].state = SERVO_CONTROL_RUNNING;
        return ERR_OK;
    }
    if (result == ERR_BUSY) {
        s_channels[servo].state = SERVO_CONTROL_START_PENDING;
        s_pending_mask = mask;
        return ERR_BUSY;
    }
    return fatal_failure(result);
#endif
}

static ErrorCode_e drive_channels(uint32_t mask, uint32_t pulse_us)
{
    uint32_t starting_mask = 0U;
    ErrorCode_e result;

    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        if ((mask & SERVO_CHANNEL_MASK(i)) == 0U) { continue; }
        result = ServoControl_SetTarget((Servo_Id_e)i, pulse_us);
        if (result != ERR_OK) { return result; }
        if (s_channels[i].state != SERVO_CONTROL_RUNNING) {
            starting_mask |= SERVO_CHANNEL_MASK(i);
        }
    }
    if (starting_mask == 0U) { return ERR_OK; }

    /*
     * 先完成所有目标预装载，再向 Servo/BSP 提交启动掩码。全部输出关闭时
     * BSP 一次 UG 后批量使能；已有输出运行时立即返回 BUSY，不在此等待。
     */
    result = Servo_TryStartChannels(starting_mask);
    if (result == ERR_OK) {
        for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
            if ((starting_mask & SERVO_CHANNEL_MASK(i)) != 0U) {
                s_channels[i].state = SERVO_CONTROL_RUNNING;
            }
        }
        return ERR_OK;
    }
    if (result == ERR_BUSY) {
        for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
            if ((starting_mask & SERVO_CHANNEL_MASK(i)) != 0U) {
                s_channels[i].state = SERVO_CONTROL_START_PENDING;
            }
        }
        s_pending_mask = starting_mask;
        return ERR_BUSY;
    }
    return fatal_failure(result);
}

ErrorCode_e ServoControl_Stop(Servo_Id_e servo)
{
    ErrorCode_e result;

    if (!id_valid(servo)) { return ERR_INVALID_PARAM; }
    if (!s_initialized) { return ERR_INVALID_STATE; }
    result = Servo_Stop(servo);
    if (result != ERR_OK) { return fatal_failure(result); }

    /*
     * 单路 Stop 只取消本路 pending；另一条已接受的待启动请求及其目标保留，
     * Poll 会继续完成它。StopAll/HandleFault 仍经 stop_channels_now 全清。
     */
    s_pending_mask &= ~SERVO_CHANNEL_MASK(servo);
    clear_channel(servo);
    return ERR_OK;
}

ErrorCode_e ServoControl_StopAll(void)
{
    if (!s_initialized) { return ERR_INVALID_STATE; }
    return stop_channels_now();
}

ErrorCode_e ServoControl_Poll(void)
{
    ErrorCode_e result;

    if (!s_initialized) { return ERR_INVALID_STATE; }
    if (s_fault != ERR_OK) { return s_fault; }
    if (s_pending_mask == 0U) { return ERR_OK; }

    result = Servo_TryStartChannels(s_pending_mask);
    if (result == ERR_BUSY) { return ERR_BUSY; }
    if (result != ERR_OK) { return fatal_failure(result); }

    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        if ((s_pending_mask & SERVO_CHANNEL_MASK(i)) != 0U) {
            s_channels[i].state = SERVO_CONTROL_RUNNING;
        }
    }
    s_pending_mask = 0U;
    return ERR_OK;
}

ErrorCode_e ServoControl_Execute(const Command_ParseResult_t *command)
{
    if (command == NULL || command->status != COMMAND_PARSE_OK) {
        return ERR_INVALID_PARAM;
    }
    if (command->id == COMMAND_ID_PING) { return ERR_OK; }
    if (command->id == COMMAND_ID_STOP) { return ServoControl_StopAll(); }
    if (command->id != COMMAND_ID_LEFT_PULSE
        && command->id != COMMAND_ID_RIGHT_PULSE
        && command->id != COMMAND_ID_BOTH_PULSE) {
        return ERR_INVALID_PARAM;
    }
    if (!s_initialized || s_fault != ERR_OK) { return ERR_INVALID_STATE; }

    /* 先做一次统一策略检查，B 在任何写寄存器前就拒绝未配置/越界目标。 */
    {
        ErrorCode_e policy = motion_policy_check(command->value);
        if (policy != ERR_OK) { return policy; }
    }
    if (s_pending_mask != 0U) { return ERR_BUSY; }

    if (command->id == COMMAND_ID_LEFT_PULSE) {
        return drive_channels(SERVO_CHANNEL_MASK(SERVO_ID_LEFT), command->value);
    }
    if (command->id == COMMAND_ID_RIGHT_PULSE) {
        return drive_channels(SERVO_CHANNEL_MASK(SERVO_ID_RIGHT), command->value);
    }
    return drive_channels(SERVO_CHANNELS_ALL, command->value);
}

ErrorCode_e ServoControl_HandleFault(ErrorCode_e reason)
{
    latch_fault(normalize_error(reason));
    if (!s_initialized) {
        s_pending_mask = 0U;
        for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
            s_channels[i].state = SERVO_CONTROL_FAULTED;
            s_channels[i].target_valid = false;
            s_channels[i].target_us = 0U;
        }
        return ERR_OK;
    }
    return stop_channels_now();
}

ErrorCode_e ServoControl_GetFault(void)
{
    if (!s_initialized && s_fault == ERR_OK) { return ERR_INVALID_STATE; }
    return s_fault;
}

uint32_t ServoControl_GetPendingMask(void)
{
    return s_initialized ? s_pending_mask : 0U;
}

ErrorCode_e ServoControl_GetChannelStatus(Servo_Id_e servo,
                                           Servo_Control_Status_t *status)
{
    if (!id_valid(servo) || status == NULL) { return ERR_INVALID_PARAM; }
    if (!s_initialized) {
        /* 未初始化不得报告“已安全 OFF”；保守返回 FAULTED 且无有效目标。 */
        status->state = SERVO_CONTROL_FAULTED;
        status->target_valid = false;
        status->target_us = 0U;
    } else {
        *status = s_channels[servo];
    }
    return ERR_OK;
}
