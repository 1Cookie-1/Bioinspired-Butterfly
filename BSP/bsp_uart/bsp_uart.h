/**
 * @file    bsp_uart.h
 * @brief   USART2（蓝牙）非阻塞双向收发与 USART1（USB-TTL）非阻塞调试发送 BSP。
 *
 * 中断上下文只搬运单字节并锁存传输错误，不解析数据、不调用舵机或应用逻辑。
 * 主循环通过 BSP_Uart_GetError / BSP_Uart_ReadByte 取得错误与已接收字节，
 * 通过 BSP_Uart_WriteByte / BSP_Uart_TxPoll 非阻塞回发 Echo 字节。
 * USART2 使用 PA2(TX)/PA3(RX) 的 9600 8N1 配置。
 * USART1 调试口使用 PA9(TX)/PA10(RX) 的 115200 8N1 生成配置，仅使用发送；
 * 其 NVIC 由本 BSP 在运行时管理，不依赖 CubeMX 生成 USART1 中断代码。
 */
#ifndef BSP_UART_H
#define BSP_UART_H

#include "error_code.h"
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** 单生产者（USART2 ISR）单消费者（主循环）环形缓冲容量，另留一个槽区分满/空。 */
#define BSP_UART_RX_CAPACITY 64U

/** USART2 Echo 发送队列容量（正在由 HAL 发送的一字节不占队列槽）。 */
#define BSP_UART_TX_CAPACITY 128U

/** USART1 调试发送队列容量（正在由 HAL 发送的一字节不占队列槽）。 */
#define BSP_DEBUG_UART_TX_CAPACITY 128U

/** TX帧接口的发送实例标识；同时用于隔离各实例的ticket。 */
typedef enum {
    BSP_UART_INSTANCE_USART2 = 0, /**< 蓝牙USART2 */
    BSP_UART_INSTANCE_USART1 = 1  /**< 调试USART1（BSP内的Debug TX引擎） */
} Bsp_Uart_Instance_e;

/** 整帧提交结果；只有ACCEPTED类结果已经把整帧交给BSP。 */
typedef enum {
    BSP_UART_TX_INVALID_PARAM = 0, /**< 指针/长度/实例/ticket输出无效，未提交 */
    BSP_UART_TX_NOT_INITIALIZED,   /**< 指定实例未初始化，未提交 */
    BSP_UART_TX_CHANNEL_ERROR,     /**< 已锁存通道错误，未接受新帧 */
    BSP_UART_TX_NO_SPACE,          /**< 完整帧放不进当前剩余环空间，未提交 */
    BSP_UART_TX_ACCEPTED,          /**< 整帧已提交并取得有效ticket；不保证已发完 */
    BSP_UART_TX_START_FAILED       /**< 整帧已提交归BSP，首次HAL启动失败且通道已锁存 */
} Bsp_Uart_TxResult_e;

/** 已提交帧的完成凭据；由整帧接口填写，不拥有缓冲区，也不可跨generation使用。 */
typedef struct {
    uint32_t generation;       /**< 提交时TX引擎的generation */
    uint32_t completed_target; /**< 包含前置active/排队字节后的TxCplt目标计数 */
    Bsp_Uart_Instance_e instance;
    bool valid;                /**< 仅ACCEPTED返回的ticket为true */
} Bsp_Uart_TxTicket_t;

typedef enum {
    BSP_UART_TX_TICKET_INVALID = 0, /**< 空/未初始化/实例不符/Abort或重初始化后的旧代 */
    BSP_UART_TX_TICKET_PENDING,     /**< 本代有效且尚未达到完成目标 */
    BSP_UART_TX_TICKET_COMPLETE,    /**< 目标字节已由TxCplt确认完成 */
    BSP_UART_TX_TICKET_FAILED       /**< 本代有效但通道已锁存错误，目标未达到 */
} Bsp_Uart_TxTicketState_e;

/**
 * @brief  非阻塞提交一整帧到USART2或USART1调试TX引擎（主循环调用）。
 *         先检查完整长度能否放入现有TX环，再复制并提交；NO_SPACE不写环。
 *         ACCEPTED时整帧归BSP所有，HAL_BUSY由后续Poll内部重试，调用者不可重交。
 *         START_FAILED时整帧已经入环但首次启动失败且错误已锁存，同样不可重交；
 *         该结果不产生有效ticket。所有失败输出ticket都会清零。
 *         成功只表示BSP接受/启动发送，不代表蓝牙空口或手机收到。
 * @param  instance BSP UART实例。
 * @param  data 非空完整帧字节。
 * @param  length 1..BSP_UART_TX_CAPACITY的帧长。
 * @param  ticket 非空输出；仅ACCEPTED返回时valid=true。
 * @return BSP_UART_TX_INVALID_PARAM/NOT_INITIALIZED/CHANNEL_ERROR/NO_SPACE/
 *         ACCEPTED/START_FAILED；NO_SPACE和未接受错误保持队列、计数、错误不变。
 */
Bsp_Uart_TxResult_e BSP_Uart_TryWriteFrame(Bsp_Uart_Instance_e instance,
                                          const uint8_t *data, uint16_t length,
                                          Bsp_Uart_TxTicket_t *ticket);

/**
 * @brief  查询ticket状态；只读，不清发送计数、不修改使用中ticket。
 *         generation不匹配（含Abort/reinit后）一律INVALID；当前代达到目标为
 *         COMPLETE，未达到但通道锁存错误为FAILED，否则PENDING。
 *         使用无符号模回绕差判断完成，不直接比较completed与target大小。
 */
Bsp_Uart_TxTicketState_e BSP_Uart_GetTxTicketState(const Bsp_Uart_TxTicket_t *ticket);

/**
 * @brief  只读查询指定实例TX环剩余槽数（capacity-count）。
 *         active_byte不占count，也不算空闲容量；未初始化/无效实例返回0。
 */
uint16_t BSP_Uart_GetTxFree(Bsp_Uart_Instance_e instance);

/**
 * @brief 只读返回指定实例当前TX generation（包含未初始化/已Abort后的值）。
 *        Abort或真正重新初始化递增；无效实例返回0。用于适配层确认旧所有权已失效。
 */
uint32_t BSP_Uart_GetTxGeneration(Bsp_Uart_Instance_e instance);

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
 * @return ERR_OK 正常；ERR_BUSY 接收环形缓冲满或 Echo 发送队列满；ERR_HW_FAULT
 *         表示 HAL 报文错误（PE/NE/FE/ORE）、接收重挂失败或 USART2 发送失败。
 *         错误锁存直至重新初始化。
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
 * @brief  停止 USART2 接收和 Echo 发送并丢弃发送缓冲；供故障边界调用，可重复调用。
 *         禁用 USART2 NVIC、取消 HAL 接收与发送并复位对应状态；不改变引脚
 *         或波特率，不证明外部蓝牙已停止发送。每次调用递增USART2 TX generation，
 *         使之前取得的ticket失效；错误锁存保持可查询。
 * @return ERR_OK 成功或未初始化；ERR_HW_FAULT 底层取消失败。
 */
ErrorCode_e BSP_Uart_Abort(void);

/** @brief USART2_IRQHandler 的唯一转发入口；仅转交 HAL_UART_IRQHandler。 */
void BSP_Uart_IrqHandler(void);

/**
 * @brief  非阻塞入队一个 USART2 Echo 回发字节。
 *         仅在主循环调用。发送器空闲时将队首复制到静态暂存并启动单字节
 *         HAL_UART_Transmit_IT；不等待 TXE/TC。
 * @return ERR_OK 已入队；ERR_INVALID_STATE 未初始化或已有接收/发送错误；
 *         ERR_HW_FAULT 发送启动返回其他 HAL 错误；ERR_BUSY Echo 队列满。
 *         队列满/发送错误是生产链路故障：会锁存 GetError 并禁用 USART2 IRQ，
 *         由 App_Link/App 进入既有故障路径；不会静默丢弃后继续声称成功。
 */
ErrorCode_e BSP_Uart_WriteByte(uint8_t byte);

/**
 * @brief  主循环推进 USART2 Echo 发送队列，不等待 TXE/TC。
 *         每次最多启动一个单字节 HAL_UART_Transmit_IT。HAL_BUSY 保留队首，
 *         下一轮重试；发送完成后 USART2 TC 中断清 busy，主循环继续发送下一字节。
 */
void BSP_Uart_TxPoll(void);

/** @brief 已由 HAL TxCplt 回调确认完成的 USART2 Echo 字节数。 */
uint32_t BSP_Uart_GetTxCompletedCount(void);

/** @brief 因 USART2 Echo 队列满、未初始化或发送错误而未入队的字节数。 */
uint32_t BSP_Uart_GetTxDroppedCount(void);

/**
 * @brief  初始化 USART1 调试发送，仅使用 TX，不启动调试接收。
 *         运行时禁用/清除 USART1 NVIC、调用返回状态的 MX_USART1_UART_Init，
 *         成功后将优先级设为 2/0（低于 USART2 的 1/0）并最后使能 USART1_IRQn。
 * @return ERR_OK 成功或已经初始化；ERR_HW_FAULT HAL 初始化失败，NVIC 保持禁用。
 */
ErrorCode_e BSP_DebugUart_Init(void);

/**
 * @brief  非阻塞入队原始调试字节，满时只丢弃调试副本并增加 dropped 计数。
 *         仅在主循环调用；未初始化或调试发送已经锁存错误时也只计 dropped，
 *         不返回错误、不影响 USART2 接收或应用故障状态。若发送器空闲，将尝试
 *         启动队列首字节。
 */
void BSP_DebugUart_WriteByte(uint8_t byte);

/**
 * @brief  主循环推进调试发送队列，不等待 TXE/TC。
 *         每次最多启动一个单字节 HAL_UART_Transmit_IT；发送完成后由 USART1
 *         IRQ 的完成回调清除忙标志并唤醒主循环继续。HAL_BUSY 保留队首值，下一轮
 *         重试；其他 HAL 错误只锁存本调试通道的错误并禁用 USART1 IRQ。
 */
void BSP_DebugUart_Poll(void);

/** @brief 返回调试发送锁存的错误；ERR_OK 或 ERR_HW_FAULT，不传入 USART2 故障。 */
ErrorCode_e BSP_DebugUart_GetError(void);

/** @brief 已由 HAL TxCplt 回调确认完成的调试字节数。 */
uint32_t BSP_DebugUart_GetCompletedCount(void);

/** @brief 因调试队列满、未初始化或调试错误而未入队的调试副本数量。 */
uint32_t BSP_DebugUart_GetDroppedCount(void);

/** @brief USART1_IRQHandler 唯一转发入口；仅转交 HAL_UART_IRQHandler(&huart1)。 */
void BSP_DebugUart_IrqHandler(void);

#ifdef __cplusplus
}
#endif

#endif /* BSP_UART_H */
