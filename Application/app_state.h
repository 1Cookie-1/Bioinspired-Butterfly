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
    APP_STATE_READY   = 2,   /**< 就绪（已布防，未动作） */
    APP_STATE_RUNNING = 3,   /**< 运行（执行扑翼动作） */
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

/**
 * @brief  初始化状态机（进入 INIT，清空事件队列）。
 */
void App_State_Init(void);

/**
 * @brief  投递一个事件到队列。
 * @param  event 事件。
 * @return ERR_OK 成功；ERR_INVALID_PARAM 事件非法；ERR_BUSY 队列满。
 */
ErrorCode_e App_State_PostEvent(App_Event_e event);

/**
 * @brief  获取当前状态。
 * @return 当前状态。
 */
App_State_e App_State_Get(void);

/**
 * @brief  处理队列中的一个事件（若存在），执行状态迁移。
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
