/**
 * @file    app_state.c
 * @brief   整机状态机实现：固定长度静态事件队列 + 显式迁移函数。
 * @note    不依赖 HAL/BSP，不使用动态内存，可用于 PC 端单元测试。
 */
#include "app_state.h"
#include <stdbool.h>
#include <stdint.h>

#define EVENT_QUEUE_SIZE 8U

static App_State_e s_state;
static App_Event_e s_queue[EVENT_QUEUE_SIZE];
static uint8_t s_head;   /**< 队头 */
static uint8_t s_tail;   /**< 队尾（下一个写入位置） */
static uint8_t s_count;  /**< 队列元素个数 */

static bool queue_is_full(void)
{
    return s_count >= EVENT_QUEUE_SIZE;
}

static bool queue_is_empty(void)
{
    return s_count == 0U;
}

static void queue_push(App_Event_e event)
{
    if (queue_is_full()) {
        return;
    }
    s_queue[s_tail] = event;
    s_tail = (uint8_t)((s_tail + 1U) % EVENT_QUEUE_SIZE);
    ++s_count;
}

static App_Event_e queue_pop(void)
{
    App_Event_e event;
    if (queue_is_empty()) {
        return APP_EVENT_NONE;
    }
    event  = s_queue[s_head];
    s_head = (uint8_t)((s_head + 1U) % EVENT_QUEUE_SIZE);
    --s_count;
    return event;
}

/**
 * @brief  状态迁移规则（显式实现，避免二维表默认值歧义）。
 * @param  state 当前状态。
 * @param  event 事件。
 * @return 目标状态；APP_STATE_COUNT 表示非法迁移。
 */
static App_State_e transition(App_State_e state, App_Event_e event)
{
    switch (state) {
    case APP_STATE_INIT:
        if (event == APP_EVENT_INIT_DONE) { return APP_STATE_IDLE; }
        if (event == APP_EVENT_FAULT)     { return APP_STATE_ERROR; }
        break;
    case APP_STATE_IDLE:
        if (event == APP_EVENT_START_REQUEST) { return APP_STATE_READY; }
        if (event == APP_EVENT_FAULT)         { return APP_STATE_ERROR; }
        break;
    case APP_STATE_READY:
        if (event == APP_EVENT_START_REQUEST) { return APP_STATE_RUNNING; }
        if (event == APP_EVENT_STOP_REQUEST)  { return APP_STATE_IDLE; }
        if (event == APP_EVENT_FAULT)         { return APP_STATE_ERROR; }
        break;
    case APP_STATE_RUNNING:
        if (event == APP_EVENT_STOP_REQUEST) { return APP_STATE_IDLE; }
        if (event == APP_EVENT_FAULT)        { return APP_STATE_ERROR; }
        break;
    case APP_STATE_ERROR:
        /* 故障锁存：任何事件都不清除 ERROR，只能系统复位 */
        break;
    default:
        break;
    }
    return APP_STATE_COUNT; /* 非法迁移 */
}

void App_State_Init(void)
{
    s_state = APP_STATE_INIT;
    s_head  = 0U;
    s_tail  = 0U;
    s_count = 0U;
}

App_State_e App_State_Get(void)
{
    return s_state;
}

ErrorCode_e App_State_PostEvent(App_Event_e event)
{
    if (event <= APP_EVENT_NONE || event >= APP_EVENT_COUNT) {
        return ERR_INVALID_PARAM;
    }
    if (queue_is_full()) {
        return ERR_BUSY;
    }
    queue_push(event);
    return ERR_OK;
}

ErrorCode_e App_State_Update(void)
{
    App_Event_e event;
    App_State_e next;

    /* 非法状态（如内存异常）安全兜底：强制进入 ERROR */
    if (s_state >= APP_STATE_COUNT) {
        s_state = APP_STATE_ERROR;
        return ERR_INVALID_STATE;
    }

    event = queue_pop();
    if (event == APP_EVENT_NONE) {
        return ERR_OK;
    }

    next = transition(s_state, event);
    if (next == APP_STATE_COUNT) {
        return ERR_INVALID_STATE; /* 非法迁移：丢弃该事件 */
    }

    s_state = next;
    return ERR_OK;
}

const char *App_State_Name(App_State_e state)
{
    switch (state) {
    case APP_STATE_INIT:    return "INIT";
    case APP_STATE_IDLE:    return "IDLE";
    case APP_STATE_READY:   return "READY";
    case APP_STATE_RUNNING: return "RUNNING";
    case APP_STATE_ERROR:   return "ERROR";
    default:                return "UNKNOWN";
    }
}
