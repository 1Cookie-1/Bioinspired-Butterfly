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

/** 状态机任务：处理一个待处理事件 */
static void task_state_update(void)
{
    (void)App_State_Update();
}

/** 按键任务：按下边沿触发启动/停止/故障清除 */
static void task_key_scan(void)
{
    bool cur = BSP_Key_IsPressed();
    App_State_e st;

    if (cur && !s_key_prev) { /* 检测到按下边沿 */
        st = App_State_Get();
        if (st == APP_STATE_IDLE || st == APP_STATE_READY) {
            (void)App_State_PostEvent(APP_EVENT_START_REQUEST);
        } else if (st == APP_STATE_RUNNING) {
            (void)App_State_PostEvent(APP_EVENT_STOP_REQUEST);
        }
        /* ERROR：故障锁存，按键不处理 */
    }
    s_key_prev = cur;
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

void App_Scheduler_Init(void)
{
    s_last_state = BSP_Time_GetMs();
    s_last_key   = BSP_Time_GetMs();
    s_last_led   = BSP_Time_GetMs();
    s_led_toggle_time = BSP_Time_GetMs();
    s_led_on     = false;
    s_key_prev   = BSP_Key_IsPressed();
    BSP_Led_Off();
}

ErrorCode_e App_Scheduler_Run(void)
{
    TimeMs_t now = BSP_Time_GetMs();

    if (Common_Time_ElapsedMs(now, s_last_state) >= APP_STATE_PERIOD_MS) {
        s_last_state = now;
        task_state_update();
    }
    if (Common_Time_ElapsedMs(now, s_last_key) >= APP_KEY_SCAN_PERIOD_MS) {
        s_last_key = now;
        task_key_scan();
    }
    if (Common_Time_ElapsedMs(now, s_last_led) >= APP_LED_PERIOD_MS) {
        s_last_led = now;
        task_led_update();
    }

    return ERR_OK;
}
