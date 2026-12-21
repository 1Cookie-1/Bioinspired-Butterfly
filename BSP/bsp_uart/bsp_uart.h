/**
 * @file    bsp_uart.h
 * @brief   USART2（蓝牙）非阻塞接收 BSP。
 *
 * 中断上下文只搬运单字节并锁存传输错误，不解析数据、不调用舵机或应用逻辑。
 * 主循环通过 BSP_Uart_GetError / BSP_Uart_ReadByte 取得错误与已接收字节。
 * 当前仅使用 PA2(TX)/PA3(RX) 上由 CubeMX 配置的 9600 8N1 USART2。
 */
#ifndef BSP_UART_H
#define BSP_UART_H

#include "error_code.h"
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 单生产者（USART2 ISR）单消费者（主循环）环形缓冲容量，另留一个槽区分满/空。 */
#define BSP_UART_RX_CAPACITY 64U

/**
 * @brief  初始化 USART2 并启动单字节中断接收。
 *         先禁 USART2 NVIC、清挂起，调用 MX_USART2_UART_Init，成功挂接首字节后
 *         配置优先级 1/0（分组 4，高于 SysTick 15）最后使能 IRQ。
 * @return ERR_OK 成功或已经初始化；ERR_HW_FAULT 初始化、接收挂接或清理失败。
 *         失败时 NVIC 保持禁用、不接受应用读取，可由 App 进入统一故障路径。
 */
ErrorCode_e BSP_Uart_Init(void);

/**
 * @brief  返回接收路径锁存的第一个致命错误，仅主循环读取。
 * @return ERR_OK 正常；ERR_BUSY 接收环形缓冲满；ERR_HW_FAULT 表示 HAL 报文
 *         错误（PE/NE/FE/ORE）或重新挂接接收失败。错误锁存直至重新初始化。
 */
ErrorCode_e BSP_Uart_GetError(void);

/**
 * @brief  主循环取走一个已接收字节，不等待硬件。
 * @param  byte 输出缓冲，不可为空。
 * @return ERR_OK 取得一字节；ERR_NOT_FOUND 当前无数据；
 *         ERR_INVALID_PARAM 空指针；ERR_INVALID_STATE 未初始化；
 *         已锁存的接收错误（此后不可再取数据）。
 */
ErrorCode_e BSP_Uart_ReadByte(uint8_t *byte);

/**
 * @brief  停止接收并丢弃缓冲数据；供应用故障边界调用，可重复调用。
 *         禁用 USART2 NVIC、关闭 HAL 接收中断并复位 HAL 接收状态；不改变引脚
 *         或波特率，不证明外部蓝牙已停止发送。错误锁存保持可查询。
 * @return ERR_OK 成功或未初始化；ERR_HW_FAULT 底层取消失败。
 */
ErrorCode_e BSP_Uart_Abort(void);

/** @brief USART2_IRQHandler 的唯一转发入口；仅转交 HAL_UART_IRQHandler。 */
void BSP_Uart_IrqHandler(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_UART_H */
