/**
 * @file    app_link.h
 * @brief   Application 主循环侧的蓝牙文本行解析、响应与调试镜像服务。
 *
 * 从 USART2 BSP 取出已接收字节并报告传输错误；每个原始 RX 字节复制到
 * USART1 调试镜像，并由有界行解析器识别 P/L/R/B/S。P 仅通信；合法运动/
 * 停止意图交给 ServoControl 执行管理层，本模块不直接访问 Servo/PWM。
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
 *         APP_LINK_RX_BUDGET 个字节。原始字节复制到 USART1 调试队列；喂入
 *         行解析器，仅在收到 LF 后向 USART2 非阻塞排队 ASCII 响应。
 *         不等待数据。合法 L/R/B/S 在回复语法确认前交 ServoControl_Execute；
 *         安全拒绝/PENDING 不改变文本，硬件执行失败不回复成功并返回错误。
 * @return ERR_OK 正常、暂无数据或字节尚未成行；USART2/UART 响应错误；
 *         ServoControl 的硬件执行错误；内部解析结果非法 ERR_INVALID_STATE。
 *         调试镜像的满/错误不会改变返回值；OK,PARSED 仅证明语法。
 */
ErrorCode_e App_Link_Poll(void);

/** @brief 返回主循环已从 UART BSP 取走的累计字节数，仅供诊断。 */
uint32_t App_Link_GetRxCount(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_LINK_H */
