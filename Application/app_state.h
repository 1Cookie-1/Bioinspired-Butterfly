/**
 * @file    app_state.h
 * @brief   整机状态机接口。
 *          状态：INIT -> IDLE -> READY -> RUNNING -> IDLE（停止回安全待机），
 *          异常进入 ERROR（锁存，仅复位可清除）。
 *          本模块为纯逻辑（不依赖 HAL/BSP），可用于 PC 端单元测试。
 */
#ifndef APP_STATE_H
#define APP_STATE_H

#include "error_code.h"

#ifdef __cplusplus
extern "C" {
#endif

/** 整机状态 */
typedef enum {
    APP_STATE_INIT    = 0,   /**< 初始化 */
    APP_STATE_IDLE    = 1,   /**< 待机（执行器安全关闭） */
    APP_STATE_READY   = 2,   /**< 软件演示状态，不代表执行器授权 */
    APP_STATE_RUNNING = 3,   /**< 软件演示状态，不代表实际动作 */
    APP_STATE_ERROR   = 4,   /**< 故障 */
    APP_STATE_COUNT   = 5
} App_State_e;

/** 状态机事件 */
typedef enum {
    APP_EVENT_NONE          = 0,
    APP_EVENT_INIT_DONE     = 1,   /**< 初始化完成 */
    APP_EVENT_START_REQUEST = 2,   /**< 启动请求 */
    APP_EVENT_STOP_REQUEST  = 3,   /**< 停止请求 */
    APP_EVENT_FAULT         = 4,   /**< 故障发生 */
    APP_EVENT_COUNT         = 5
} App_Event_e;

/** 首个故障的来源与原始错误码；仅系统复位清除。 */
typedef enum {
    APP_FAULT_NONE = 0,
    APP_FAULT_BOARD_INIT,
    APP_FAULT_TIME_INIT,
    APP_FAULT_GPIO_INIT,
    APP_FAULT_PWM_INIT,
    APP_FAULT_SCHEDULER_INIT,
    APP_FAULT_STATE,
    APP_FAULT_SCHEDULER,
    APP_FAULT_ACTUATOR,
    APP_FAULT_EXTERNAL,
    APP_FAULT_SERVO_INIT,
    APP_FAULT_UART_INIT,
    APP_FAULT_UART,
    APP_FAULT_DEBUG_INIT,
    APP_FAULT_SERVO_EXEC,
    APP_FAULT_COUNT
} App_FaultSource_e;

typedef struct {
    App_FaultSource_e source;
    ErrorCode_e code;
} App_Fault_t;

/** 同步锁存故障、清空普通队列；保留首因，不依赖队列容量。 */
void App_State_LatchFault(App_FaultSource_e source, ErrorCode_e code);
App_Fault_t App_State_GetFault(void);

/**
 * @brief  冷启动初始化；重复调用不改变状态或故障。仅 MCU 复位可恢复。
 */
void App_State_Init(void);

/**
 * @brief  投递一个事件到队列。
 * @param  event 事件。
 * @return ERR_OK 成功；ERR_INVALID_PARAM 事件非法；ERR_BUSY 队列满/停止待处理；
 *         ERR_INVALID_STATE 故障锁存或状态非法。
 * @note FAULT 同步锁存；STOP 使用独立优先标志并清空旧事件，均不受队列满影响。
 *       仅主循环上下文使用，非 ISR/多线程队列。
 */
ErrorCode_e App_State_PostEvent(App_Event_e event);

/**
 * @brief  获取当前状态。
 * @return 当前状态。
 */
App_State_e App_State_Get(void);

/**
 * @brief  优先处理停止，否则处理队列中的一个事件；ERROR 不再处理普通事件。
 * @return ERR_OK 成功（含无事件）；ERR_INVALID_STATE 非法迁移（事件被丢弃）。
 */
ErrorCode_e App_State_Update(void);

/**
 * @brief  获取状态名称字符串。
 * @param  state 状态。
 * @return 状态名（不可修改，恒非空）。
 */
const char *App_State_Name(App_State_e state);

#ifdef __cplusplus
}
#endif

#endif /* APP_STATE_H */
