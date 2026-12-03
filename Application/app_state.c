/** Pure state machine: normal FIFO, synchronous fault latch, priority stop. */
#include "app_state.h"
#include <stdbool.h>
#include <stdint.h>

#define EVENT_QUEUE_SIZE 8U

static App_State_e s_state;
static App_Fault_t s_fault;
static bool s_initialized;
static bool s_stop_pending;
static App_Event_e s_queue[EVENT_QUEUE_SIZE];
static uint8_t s_head;
static uint8_t s_tail;
static uint8_t s_count;

static void clear_queue(void)
{
    s_head = 0U;
    s_tail = 0U;
    s_count = 0U;
}

static bool valid_state(void)
{
    return (unsigned)s_state < APP_STATE_COUNT;
}

void App_State_Init(void)
{
    if (s_initialized || s_fault.code != ERR_OK) { return; }
    s_initialized = true;
    s_state = APP_STATE_INIT;
    s_stop_pending = false;
    clear_queue();
}

void App_State_LatchFault(App_FaultSource_e source, ErrorCode_e code)
{
    if (s_fault.code == ERR_OK) {
        s_fault.source = (source > APP_FAULT_NONE && source < APP_FAULT_COUNT)
                       ? source : APP_FAULT_EXTERNAL;
        s_fault.code = (code == ERR_OK) ? ERR_UNKNOWN : code;
    }
    s_state = APP_STATE_ERROR;
    s_stop_pending = false;
    clear_queue();
}

App_Fault_t App_State_GetFault(void) { return s_fault; }
App_State_e App_State_Get(void) { return s_state; }

ErrorCode_e App_State_PostEvent(App_Event_e event)
{
    if (event <= APP_EVENT_NONE || event >= APP_EVENT_COUNT) {
        return ERR_INVALID_PARAM;
    }
    if (!valid_state()) {
        App_State_LatchFault(APP_FAULT_STATE, ERR_INVALID_STATE);
        return ERR_INVALID_STATE;
    }
    if (event == APP_EVENT_FAULT) {
        App_State_LatchFault(APP_FAULT_EXTERNAL, ERR_HW_FAULT);
        return ERR_OK;
    }
    if (event == APP_EVENT_STOP_REQUEST) {
        clear_queue();
        s_stop_pending = (s_state != APP_STATE_ERROR);
        return ERR_OK;
    }
    if (s_state == APP_STATE_ERROR) { return ERR_INVALID_STATE; }
    if (s_stop_pending || s_count == EVENT_QUEUE_SIZE) { return ERR_BUSY; }
    s_queue[s_tail] = event;
    s_tail = (uint8_t)((s_tail + 1U) % EVENT_QUEUE_SIZE);
    ++s_count;
    return ERR_OK;
}

ErrorCode_e App_State_Update(void)
{
    App_Event_e event;
    if (!valid_state()) {
        App_State_LatchFault(APP_FAULT_STATE, ERR_INVALID_STATE);
        return ERR_INVALID_STATE;
    }
    if (s_state == APP_STATE_ERROR) { return ERR_OK; }
    if (s_stop_pending) {
        s_stop_pending = false;
        /* STOP is idempotent in INIT/IDLE; READY/RUNNING return to IDLE. */
        if (s_state != APP_STATE_INIT) { s_state = APP_STATE_IDLE; }
        return ERR_OK;
    }
    if (s_count == 0U) { return ERR_OK; }
    event = s_queue[s_head];
    s_head = (uint8_t)((s_head + 1U) % EVENT_QUEUE_SIZE);
    --s_count;
    switch (s_state) {
    case APP_STATE_INIT:
        if (event == APP_EVENT_INIT_DONE) { s_state = APP_STATE_IDLE; return ERR_OK; }
        break;
    case APP_STATE_IDLE:
        if (event == APP_EVENT_START_REQUEST) { s_state = APP_STATE_READY; return ERR_OK; }
        break;
    case APP_STATE_READY:
        if (event == APP_EVENT_START_REQUEST) { s_state = APP_STATE_RUNNING; return ERR_OK; }
        break;
    default:
        break;
    }
    /* Invalid transitions are reported for application output shutdown. */
    return ERR_INVALID_STATE;
}

const char *App_State_Name(App_State_e state)
{
    switch (state) {
    case APP_STATE_INIT:    return "INIT";
    case APP_STATE_IDLE:    return "IDLE";
    case APP_STATE_READY:   return "READY";
    case APP_STATE_RUNNING: return "RUNNING";
    case APP_STATE_ERROR:   return "ERROR";
    default:               return "UNKNOWN";
    }
}
