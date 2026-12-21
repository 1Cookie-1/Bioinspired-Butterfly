/**
 * @file    servo.c
 * @brief   逻辑舵机实现：逻辑编号映射到 BSP PWM 单通道接口。
 */
#include "servo.h"
#include "bsp_pwm.h"
#include "hardware_config.h"
#include <stdbool.h>

/*
 * 当前 TIM3 配置为 72 MHz / (PSC 71 + 1)，每个计数恰好 1 µs，因此微秒值可
 * 直接作为比较值传给 BSP。若 PSC 或定时器时钟变化，必须重新核对单位换算；
 * 该静态断言的目的是让配置变化在编译期显式暴露，而不是静默产生错误脉宽。
 */
_Static_assert(HW_PWM_TIM_TICK_US == 1U,
               "Servo_SetPulseUs assumes 1 us per TIM3 count; review pulse conversion.");

/* 逻辑舵机编号 -> PWM 通道。当前映射尚未经过实物验证。 */
static const Bsp_Pwm_Channel_e s_pwm_channel[SERVO_ID_COUNT] = {
    [SERVO_ID_LEFT] = BSP_PWM_CH1,
    [SERVO_ID_RIGHT] = BSP_PWM_CH2
};

static bool s_initialized;
static bool s_running[SERVO_ID_COUNT];

static bool servo_valid(Servo_Id_e servo)
{
    return (unsigned)servo < (unsigned)SERVO_ID_COUNT;
}

ErrorCode_e Servo_Init(void)
{
    ErrorCode_e result = ERR_OK;

    /* 初始化失败或重新初始化失败都不能留下“已初始化”状态。 */
    s_initialized = false;
    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        ErrorCode_e step = BSP_Pwm_StopChannel(s_pwm_channel[i]);
        if (step == ERR_OK) {
            s_running[i] = false;
        }
        if (result == ERR_OK) { result = step; }
    }
    if (result == ERR_OK) { s_initialized = true; }
    return result;
}

ErrorCode_e Servo_Start(Servo_Id_e servo)
{
    if (!servo_valid(servo)) { return ERR_INVALID_PARAM; }
    if (!s_initialized) { return ERR_INVALID_STATE; }
    /* 每路独立记录运行状态；重复启动是幂等的，不能回退关闭已运行通道。 */
    if (s_running[servo]) { return ERR_OK; }
    ErrorCode_e result = BSP_Pwm_StartChannel(s_pwm_channel[servo]);
    if (result == ERR_OK) {
        s_running[servo] = true;
    }
    return result;
}

ErrorCode_e Servo_TryStartChannels(uint32_t channel_mask)
{
    uint32_t bsp_mask = 0U;
    uint32_t requested = channel_mask;
    ErrorCode_e result;

    if (channel_mask == 0U || (channel_mask & ~SERVO_CHANNELS_ALL) != 0U) {
        return ERR_INVALID_PARAM;
    }
    if (!s_initialized) { return ERR_INVALID_STATE; }

    for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
        if ((channel_mask & SERVO_CHANNEL_MASK(i)) != 0U) {
            bsp_mask |= BSP_PWM_CHANNEL_MASK(s_pwm_channel[i]);
        }
    }
    result = BSP_Pwm_TryStartChannels(bsp_mask);
    if (result == ERR_OK) {
        for (unsigned i = 0U; i < (unsigned)SERVO_ID_COUNT; ++i) {
            if ((requested & SERVO_CHANNEL_MASK(i)) != 0U) { s_running[i] = true; }
        }
    }
    return result;
}

ErrorCode_e Servo_Stop(Servo_Id_e servo)
{
    /* 停止不依赖初始化状态，便于在初始化前或故障路径中安全关闭。 */
    if (!servo_valid(servo)) { return ERR_INVALID_PARAM; }
    ErrorCode_e result = BSP_Pwm_StopChannel(s_pwm_channel[servo]);
    /* 停止失败时不能把该路标为已停止；重复停止会再次尝试。 */
    if (result == ERR_OK) {
        s_running[servo] = false;
    }
    return result;
}

ErrorCode_e Servo_SetPulseUs(Servo_Id_e servo, uint32_t pulse_us)
{
    if (!servo_valid(servo)) { return ERR_INVALID_PARAM; }
    /* 0 保留给停止后的比较值；当前仅校验定时器窗口，不校验舵机规格。 */
    if (pulse_us == 0U || pulse_us > HW_PWM_TIM_PERIOD) {
        return ERR_INVALID_PARAM;
    }
    if (!s_initialized) { return ERR_INVALID_STATE; }
    return BSP_Pwm_SetPulse(s_pwm_channel[servo], pulse_us);
}
