/**
 * @file    app_entry.c
 * @brief   固件真实入口。
 *          通过 GNU ld 的 --wrap=main，将启动文件对 main 的引用重定向到
 *          __wrap_main，从而保持 CubeMX 生成的 Core/Src/main.c 不被修改。
 */
#include "app.h"
#include "bsp_board.h"

int __wrap_main(void);

int __wrap_main(void)
{
    ErrorCode_e result = Bsp_Board_Init();
    if (result == ERR_OK) {
        App_Init();                 /* 内部确保执行器保持安全关闭 */
    } else {
        App_Fault_Handler();        /* 板级初始化失败 -> 进入 ERROR */
    }

    for (;;) {
        App_Loop();
        Bsp_Board_Idle();           /* WFI 等待 SysTick，无 RTOS */
    }
}
