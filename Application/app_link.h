/**
 * @file    app_link.h
 * @brief   Application 主循环侧的蓝牙字节接收服务。
 *
 * 只负责从 USART2 BSP 取出已接收字节并报告传输错误；本阶段没有确认的命令
 * 协议，因此不解释字节、不启动舵机，也不执行任何飞行动作。
 */
#ifndef APP_LINK_H
#define APP_LINK_H

#include "error_code.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief  在主循环中检查 UART 错误，并有界地取走至多 APP_LINK_RX_BUDGET 个字节。
 *         不等待新数据；没有数据时返回 ERR_OK。当前已取走的字节仅累计诊断计数，
 *         不进行应用语义解析或舵机控制。
 * @return ERR_OK 正常或暂无数据；否则返回 UART BSP 锁存的错误。
 */
ErrorCode_e App_Link_Poll(void);

/** @brief 返回主循环已从 UART BSP 取走的累计字节数，仅供诊断。 */
uint32_t App_Link_GetRxCount(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_LINK_H */
