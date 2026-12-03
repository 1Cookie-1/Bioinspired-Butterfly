/**
 * @file    app_scheduler.c
 * @brief   裸机 Super Loop 调度器实现。
 *          采用固定周期分时调度，不使用 FreeRTOS。
 *
 * @note    当前按键作为启动/停止的临时触发源，其最终语义待硬件与遥控方案确认。
 *          ERROR 为锁存故障，仅系统复位可清除，按键不处理。
 */
#include "app_scheduler.h"
#include "app_state.h"
#include "app_config.h"
#include "bsp_gpio.h"
#include "bsp_time.h"
#include "common_time.h"
#include <stdbool.h>

static TimeMs_t s_last_state;
static TimeMs_t s_last_key;
static TimeMs_t s_last_led;
static TimeMs_t s_led_toggle_time;
static bool s_led_on;
static bool s_key_prev;
static bool s_key_candidate;
static bool s_key_armed;
static TimeMs_t s_key_candidate_since;
static bool s_initialized;

_Static_assert(APP_KEY_DEBOUNCE_MS >= APP_KEY_SCAN_PERIOD_MS, "Debounce must span a scan period");

/** 状态机任务：处理一个待处理事件 */
static ErrorCode_e task_state_update(void)
{
    ErrorCode_e result = App_State_Update();
    if (result != ERR_OK) {
        App_State_LatchFault(APP_FAULT_STATE, result);
    }
    return result;
}

/** 临时演示按键：稳定释放后允许一次按下；不提供执行器授权。 */
static ErrorCode_e task_key_scan(TimeMs_t now)
{
    bool raw = BSP_Key_IsPressed();
    App_State_e st;

    if (raw != s_key_candidate) {
        s_key_candidate = raw;
        s_key_candidate_since = now;
        return ERR_OK;
    }
    if (Common_Time_ElapsedMs(now, s_key_candidate_since) < APP_KEY_DEBOUNCE_MS) {
        return ERR_OK;
    }
    if (!s_key_candidate) {
        s_key_armed = true; /* 稳定释放后才允许新按下；启动时按住不会触发 */
        s_key_prev = false;
    } else if (s_key_armed && !s_key_prev) {
        s_key_armed = false;
        s_key_prev = true;
        st = App_State_Get();
        if (st == APP_STATE_IDLE || st == APP_STATE_READY) {
            return App_State_PostEvent(APP_EVENT_START_REQUEST);
        } else if (st == APP_STATE_RUNNING) {
            return App_State_PostEvent(APP_EVENT_STOP_REQUEST);
        }
        /* ERROR：故障锁存，按键不处理 */
    }
    return ERR_OK;
}

/** LED 任务：按状态显示不同闪烁节奏 */
static void task_led_update(void)
{
    App_State_e st = App_State_Get();
    TimeMs_t now = BSP_Time_GetMs();
    TimeMs_t half;

    if (st == APP_STATE_READY) {
        BSP_Led_On();       /* 就绪：常亮 */
        s_led_on = true;
        return;
    }

    if (st == APP_STATE_RUNNING || st == APP_STATE_ERROR) {
        half = APP_LED_FAULT_MS;    /* 运行/故障：快速闪烁 */
    } else {
        half = APP_LED_HEARTBEAT_MS;/* 待机/初始化：心跳 */
    }

    if (Common_Time_ElapsedMs(now, s_led_toggle_time) >= half) {
        s_led_toggle_time = now;
        s_led_on = !s_led_on;
        if (s_led_on) {
            BSP_Led_On();
        } else {
            BSP_Led_Off();
        }
    }
}

ErrorCode_e App_Scheduler_Init(void)
{
    TimeMs_t now = BSP_Time_GetMs();
    s_last_state = now;
    s_last_key   = now;
    s_last_led   = now;
    s_led_toggle_time = now;
    s_led_on     = false;
    s_key_candidate = BSP_Key_IsPressed();
    s_key_prev = s_key_candidate;
    s_key_armed = false;
    s_key_candidate_since = now;
    BSP_Led_Off();
    s_initialized = true;
    return ERR_OK;
}

ErrorCode_e App_Scheduler_Run(void)
{
    if (!s_initialized) { return ERR_INVALID_STATE; }
    TimeMs_t now = BSP_Time_GetMs();

    if (Common_Time_ElapsedMs(now, s_last_state) >= APP_STATE_PERIOD_MS) {
        s_last_state = now;
        ErrorCode_e result = task_state_update();
        if (result != ERR_OK) { return result; }
    }
    if (Common_Time_ElapsedMs(now, s_last_key) >= APP_KEY_SCAN_PERIOD_MS) {
        s_last_key = now;
        ErrorCode_e result = task_key_scan(now);
        if (result != ERR_OK) { return result; }
    }
    if (Common_Time_ElapsedMs(now, s_last_led) >= APP_LED_PERIOD_MS) {
        s_last_led = now;
        task_led_update();
    }

    return ERR_OK;
}
