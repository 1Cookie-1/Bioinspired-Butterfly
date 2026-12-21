/**
 * @file    app_link.h
 * @brief   Application 主循环侧的蓝牙字节接收、Echo 与调试镜像服务。
 *
 * 从 USART2 BSP 取出已接收字节并报告传输错误；同一字节原样送入 USART2
 * Echo 发送队列和 USART1 调试镜像。没有确认的命令协议，不解释字节、
 * 不启动舵机，也不执行任何飞行动作。
 */
#ifndef APP_LINK_H
#define APP_LINK_H

#include "error_code.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  在主循环中推进两个发送队列、检查 UART 错误，并有界地取走至多
 *         APP_LINK_RX_BUDGET 个字节；每个字节原样回发到 USART2 并复制到
 *         USART1 调试队列。不等待新数据，不进行应用语义解析或舵机控制。
 * @return ERR_OK 正常或暂无数据；USART2 接收错误/Echo 队列满/发送错误的
 *         UART BSP 锁存错误；调试镜像的满/错误不会改变返回值。
 */
ErrorCode_e App_Link_Poll(void);

/** @brief 返回主循环已从 UART BSP 取走的累计字节数，仅供诊断。 */
uint32_t App_Link_GetRxCount(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_LINK_H */
