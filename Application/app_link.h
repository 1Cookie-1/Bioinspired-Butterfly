/**
 * @file    app_link.h
 * @brief   主循环蓝牙文本行解析、执行结果响应、UART Ticket与资源所有权适配。
 *
 * USART2 ISR只接收；本模块的解析、执行、ResponseResources和BSP UART调用均在
 * 主循环。L/R/B先准入再调用ServoControl；S永不因响应资源不足而拒绝停止。
 */
#ifndef APP_LINK_H
#define APP_LINK_H

#include "error_code.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** App_Link诊断计数；Init清零。 */
typedef struct {
    uint32_t motion_dropped_no_resource;
    uint32_t ordinary_dropped_no_resource;
    uint32_t rx_discarded_while_draining;
    uint32_t servo_execute_calls;
    uint32_t stop_all_calls;
} App_Link_Stats_t;

/** @brief 重置解析器/响应资源/Ticket适配状态；不清RX累计计数，不访问舵机。 */
void App_Link_Init(void);

/**
 * @brief 主循环推进响应资源、UART Ticket和整帧发送，不处理新RX。
 *        NO_SPACE保留同一READY帧；ACCEPTED保存Ticket等待完成后释放；
 *        START_FAILED/真实UART错误返回错误，绝不把已提交帧重新入队。
 */
ErrorCode_e App_Link_Service(void);

/**
 * @brief 有界消费RX并处理命令；空闲/未初始化语义与旧入口兼容。
 *        新响应使用固定协议词表，OK,PARSED不再发送。普通资源不足时丢弃
 *        非动作回复或静默丢弃普通动作，绝不先执行再找响应存储。
 */
ErrorCode_e App_Link_Poll(void);

/** @brief 记录Servo故障并开始非阻塞报告阶段；idempotent，不自行停PWM。 */
void App_Link_NotifyServoFault(ErrorCode_e reason);

/** @brief 是否仍有本模块持有的事务型关键资源，供App延迟最终Abort。 */
bool App_Link_HasCriticalWork(void);

/** @brief BSP_Uart_Abort之后调用：确认旧所有权已失效并释放BSP_OWNED资源。 */
void App_Link_OnTransportAbort(void);

/** @brief 返回主循环已从UART BSP取走的累计字节数，仅供诊断。 */
uint32_t App_Link_GetRxCount(void);

/** @brief 只读诊断统计；空指针返回ERR_INVALID_PARAM。 */
ErrorCode_e App_Link_GetStats(App_Link_Stats_t *stats);

#ifdef __cplusplus
}
#endif

#endif /* APP_LINK_H */
