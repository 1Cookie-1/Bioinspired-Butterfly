#ifndef BUTTERFLY_APP_H
#define BUTTERFLY_APP_H

#include "app_state.h"

/** 关闭 PWM、初始化调度并进入 IDLE，返回初始化结果。
 * 仅在 BSP 初始化后调用一次；重复调用不能清除已锁存的故障。
 */
ErrorCode_t App_Init(void);

/** 裸机循环的一次非阻塞迭代，按软件节拍检查状态。 */
void App_Loop(void);

/** 记录首个故障、锁存 ERROR 并尝试关闭 PWM；ERROR_NONE 视为非法故障。
 * 这些应用接口均仅允许在主循环上下文调用，不支持 ISR 并发调用。
 */
void App_Fault_Handler(ErrorCode_t error);

/* 显式请求接口。当前未绑定硬件，PREPARE/START 不会使系统运行。 */
ErrorCode_t App_Request_Prepare(void);
ErrorCode_t App_Request_Start(void);
ErrorCode_t App_Request_Stop(void);
App_State_t App_Get_State(void);
ErrorCode_t App_Get_Fault(void);

#endif
