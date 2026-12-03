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
    ErrorCode_e result = App_Init();

    for (;;) {
        if (result == ERR_OK) {
            result = App_Loop();
        }
        Bsp_Board_Idle();           /* WFI 等待 SysTick，无 RTOS */
    }
}
