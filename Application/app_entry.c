#include "app.h"
#include "bsp_board.h"

/* GNU ld --wrap=main 将启动文件对 main 的引用接到这里。
 * Core/Src/main.c 保持原样，其 SystemClock_Config 仍由 BSP 使用。
 * 原 main 不执行；本入口的 MX 初始化顺序与当前 CubeMX main 对齐。
 */
int __wrap_main(void);

int __wrap_main(void)
{
    ErrorCode_t result = Bsp_Board_Init();
    if (result == ERROR_NONE) {
        result = App_Init();
    }
    if (result != ERROR_NONE) {
        App_Fault_Handler(result);
    }
    for (;;) {
        App_Loop();
        Bsp_Board_Idle();
    }
}
