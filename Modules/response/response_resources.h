/**
 * @file    response_resources.h
 * @brief   执行响应协议的固定容量资源池、事务ID、终态槽及所有权Token。
 *
 * 纯主循环模块，不包含HAL/BSP调用、不生成协议文本。普通槽3条、紧急槽E1条、
 * 终态槽T1条彼此隔离；所有载荷使用固定32字节静态布局，不使用动态内存。
 */
#ifndef RESPONSE_RESOURCES_H
#define RESPONSE_RESOURCES_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 普通响应槽数量；不包括E和T。 */
#define RESPONSE_RESOURCE_NORMAL_SLOTS 3U
/** 单条响应载荷容量（字节，不是C字符串，不要求末尾NUL）。 */
#define RESPONSE_RESOURCE_FRAME_CAPACITY 32U

/** 资源操作结果；结果码不夹带响应协议文本。 */
typedef enum {
    RESPONSE_RESULT_OK = 0,
    RESPONSE_RESULT_INVALID_PARAM,
    RESPONSE_RESULT_INVALID_TOKEN,
    RESPONSE_RESULT_INVALID_STATE,
    RESPONSE_RESULT_NO_RESOURCE,
    RESPONSE_RESULT_OVERFLOW
} Response_ResourceResult_e;

/** 普通槽状态：FREE → RESERVED → READY → BSP_OWNED → FREE。 */
typedef enum {
    RESPONSE_SLOT_FREE = 0,
    RESPONSE_SLOT_RESERVED,
    RESPONSE_SLOT_READY,
    RESPONSE_SLOT_BSP_OWNED
} Response_SlotState_e;

/** 紧急槽E状态；E只能由紧急停止结果发布接口写入。 */
typedef enum {
    RESPONSE_EMERGENCY_FREE = 0,
    RESPONSE_EMERGENCY_READY,
    RESPONSE_EMERGENCY_BSP_OWNED,
    RESPONSE_EMERGENCY_RESERVED
} Response_EmergencyState_e;

/** 管理器终态槽T状态：FREE → RESERVED → FILLED → BSP_OWNED → FREE。 */
typedef enum {
    RESPONSE_TERMINAL_FREE = 0,
    RESPONSE_TERMINAL_RESERVED,
    RESPONSE_TERMINAL_FILLED,
    RESPONSE_TERMINAL_BSP_OWNED
} Response_TerminalState_e;

/** 普通动作事务阶段。 */
typedef enum {
    RESPONSE_MOTION_RESERVED = 1,       /**< 普通槽RESERVED，T仍RESERVED */
    RESPONSE_MOTION_PENDING_REPLY,      /**< 普通槽已写非终态PENDING，T仍保留 */
    RESPONSE_MOTION_IMMEDIATE_TERMINAL, /**< 普通槽已写立即终态，T预约已释放 */
    RESPONSE_MOTION_TERMINAL_FILLED,    /**< T已写唯一异步终态 */
    RESPONSE_MOTION_CLOSED              /**< 所有资源已释放，Token失效 */
} Response_MotionState_e;

/**
 * 外部整帧提交的归一化结果（由后续BSP适配层从BSP_Uart_TxResult_e转换）。
 * 本模块不调用BSP、不保存BSP Ticket；NO_SPACE/CHANNEL_ERROR保持READY可重试，
 * ACCEPTED/START_FAILED均表示BSP已拥有整帧，状态转BSP_OWNED且不可重交。
 */
typedef enum {
    RESPONSE_BSP_NO_SPACE = 0,
    RESPONSE_BSP_ACCEPTED,
    RESPONSE_BSP_START_FAILED,
    RESPONSE_BSP_CHANNEL_ERROR
} Response_BspOutcome_e;

/** 普通动作事务Token；generation/state每次有效转换由接口回写。 */
typedef struct {
    uint32_t generation;
    uint16_t txn_id;
    uint8_t slot;  /**< 普通槽索引0..2 */
    uint8_t state; /**< Response_MotionState_e */
} Response_MotionToken_t;

/** 非事务普通响应Token；仅能操作对应普通槽。 */
typedef struct {
    uint32_t generation;
    uint8_t slot;
} Response_OrdinaryToken_t;

/** 紧急停止结果Token；独立generation和事务ID。 */
typedef struct {
    uint32_t generation;
    uint16_t txn_id;
} Response_EmergencyToken_t;

/** 只读快照，用于查询、诊断与主机测试；不暴露内部表地址。 */
typedef struct {
    Response_SlotState_e state;
    uint32_t generation;
    uint16_t txn_id;
    uint16_t length;
    uint8_t payload[RESPONSE_RESOURCE_FRAME_CAPACITY];
} Response_NormalSnapshot_t;

typedef struct {
    Response_EmergencyState_e state;
    uint32_t generation;
    uint16_t txn_id;
    uint16_t length;
    uint8_t payload[RESPONSE_RESOURCE_FRAME_CAPACITY];
} Response_EmergencySnapshot_t;

typedef struct {
    Response_TerminalState_e state;
    uint32_t generation;
    uint16_t txn_id;
    uint16_t length;
    uint8_t payload[RESPONSE_RESOURCE_FRAME_CAPACITY];
} Response_TerminalSnapshot_t;

/** 累计统计；Init清零，查询不清零。 */
typedef struct {
    uint32_t motion_reservations;
    uint32_t ordinary_acquisitions;
    uint32_t emergency_results_stored;
    uint32_t emergency_overflows;
    uint32_t txn_id_skips;
} Response_ResourceStats_t;

/** @brief 清空全部槽、E/T、ID游标回1与统计；generation计数不回退，旧Token仍失效。 */
void ResponseResources_Init(void);

/** @brief 原子预约一个普通槽、T和一个非零未存活事务ID；失败不泄漏部分资源。 */
Response_ResourceResult_e ResponseResources_AcquireMotion(Response_MotionToken_t *token);

/**
 * @brief 写非终态PENDING到已RESERVED普通槽，Phase=RESERVED→PENDING_REPLY。
 *        T保持RESERVED。载荷长度1..32；失败不改槽或Token。成功回写token.state。
 */
Response_ResourceResult_e ResponseResources_PublishPending(
    Response_MotionToken_t *token, const uint8_t *payload, uint16_t length);

/**
 * @brief 写立即终态到普通槽，RESERVED→READY；该事务不使用T，T RESERVED→FREE。
 *        Phase→IMMEDIATE_TERMINAL；之后不允许再FillTerminal生成第二终态。
 */
Response_ResourceResult_e ResponseResources_PublishImmediate(
    Response_MotionToken_t *token, const uint8_t *payload, uint16_t length);

/**
 * @brief 给仍为RESERVED的T写入该事务唯一异步终态，T→FILLED。
 *        仅PENDING_REPLY阶段可用；必须先已发布PENDING且普通槽已交BSP
 *        （BSP_OWNED）或已释放为FREE，禁止PENDING尚未移交就排终态。
 */
Response_ResourceResult_e ResponseResources_FillTerminal(
    Response_MotionToken_t *token, const uint8_t *payload, uint16_t length);

/** @brief 记录普通槽整帧提交结果；只有ACCEPTED/START_FAILED会READY→BSP_OWNED。 */
Response_ResourceResult_e ResponseResources_OnNormalBspOutcome(
    const Response_MotionToken_t *token, Response_BspOutcome_e outcome);

/** @brief 记录T整帧提交结果；只有FILLED时接受ACCEPTED/START_FAILED转BSP_OWNED。 */
Response_ResourceResult_e ResponseResources_OnTerminalBspOutcome(
    const Response_MotionToken_t *token, Response_BspOutcome_e outcome);

/**
 * @brief 释放当前事务占用的普通槽。
 *        READY表示放弃尚未提交的帧；BSP_OWNED表示调用方已确认外部所有权结束
 *        （阶段1 ticket COMPLETE/FAILED或Abort使其失效）。槽先失效再增generation。
 *        若事务仍持有/等待T则保持活动；全部资源结束才CLOSED并回写token.state。
 */
Response_ResourceResult_e ResponseResources_ReleaseNormal(Response_MotionToken_t *token);

/**
 * @brief 释放已交BSP的T（仅BSP_OWNED→FREE），先失效清内容再增generation。
 *        普通槽未释放时Token仍有效以便完成清理；全部结束才CLOSED并回写state。
 */
Response_ResourceResult_e ResponseResources_ReleaseTerminal(Response_MotionToken_t *token);

/**
 * @brief 仅放弃尚未交给BSP的T：PENDING_REPLY+RESERVED 或 TERMINAL_FILLED+FILLED。
 *        校验Token/generation/phase与T状态；先失效清内容再增generation并置
 *        terminal_done。任何BSP_OWNED（包括尚未完成Ticket）一律INVALID_STATE；
 *        不得用本接口释放已交BSP的资源。旧Token/重复调用无副作用。
 */
Response_ResourceResult_e ResponseResources_AbandonUnsentTerminal(
    Response_MotionToken_t *token);

/** @brief 取得一个非事务普通响应槽（RESERVED）；不会使用E或T。 */
Response_ResourceResult_e ResponseResources_AcquireOrdinary(Response_OrdinaryToken_t *token);

/** @brief 写普通响应载荷，槽RESERVED→READY；Token generation不变。 */
Response_ResourceResult_e ResponseResources_PublishOrdinary(
    const Response_OrdinaryToken_t *token, const uint8_t *payload, uint16_t length);

/** @brief 记录普通响应整帧结果；所有权规则与动作用普通槽相同。 */
Response_ResourceResult_e ResponseResources_OnOrdinaryBspOutcome(
    const Response_OrdinaryToken_t *token, Response_BspOutcome_e outcome);

/** @brief 释放普通响应槽（READY放弃或BSP_OWNED外部所有权结束）；同槽generation递增。 */
Response_ResourceResult_e ResponseResources_ReleaseOrdinary(
    const Response_OrdinaryToken_t *token);

/**
 * @brief 为紧急停止结果分配非零ID并写E，E FREE→READY。
 *        E非FREE立即返回OVERFLOW并累计emergency_overflows，绝不改原有内容/Token。
 *        此接口是唯一可写E的入口，普通响应与动作Token不能占用E。
 */
Response_ResourceResult_e ResponseResources_PublishEmergency(
    const uint8_t *payload, uint16_t length, Response_EmergencyToken_t *token);

/**
 * @brief 为本次紧急停止预约E并分配ID，E FREE→RESERVED；输出Token先清零。
 *        调用者取得txn_id后生成固定词表载荷，再调用PublishEmergencyPayload。
 *        E已占用返回OVERFLOW；不修改E原状态/载荷/generation。
 */
Response_ResourceResult_e ResponseResources_ReserveEmergency(
    Response_EmergencyToken_t *token);

/** @brief 填写并提交已预约的紧急结果：token RESERVED匹配、E RESERVED→READY。 */
Response_ResourceResult_e ResponseResources_PublishEmergencyPayload(
    const Response_EmergencyToken_t *token, const uint8_t *payload, uint16_t length);

/** @brief 记录E整帧结果；ACCEPTED/START_FAILED使READY→BSP_OWNED。 */
Response_ResourceResult_e ResponseResources_OnEmergencyBspOutcome(
    const Response_EmergencyToken_t *token, Response_BspOutcome_e outcome);

/** @brief 释放E（READY放弃或BSP_OWNED外部所有权结束）；先失效再增generation。 */
Response_ResourceResult_e ResponseResources_ReleaseEmergency(
    const Response_EmergencyToken_t *token);

/** @brief 只读复制快照；无效索引/空指针返回INVALID_PARAM，失败快照清零。 */
Response_ResourceResult_e ResponseResources_GetNormalSnapshot(
    uint8_t slot, Response_NormalSnapshot_t *snapshot);
Response_ResourceResult_e ResponseResources_GetEmergencySnapshot(
    Response_EmergencySnapshot_t *snapshot);
Response_ResourceResult_e ResponseResources_GetTerminalSnapshot(
    Response_TerminalSnapshot_t *snapshot);

/** @brief 只读复制统计；空指针返回INVALID_PARAM且不改状态。 */
Response_ResourceResult_e ResponseResources_GetStats(Response_ResourceStats_t *stats);

/** @brief 只读判断Token当前是否有效；不修改代次、资源或统计。 */
bool ResponseResources_IsMotionTokenValid(const Response_MotionToken_t *token);

#ifdef __cplusplus
}
#endif

#endif /* RESPONSE_RESOURCES_H */
