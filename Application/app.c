/**
 * @file    app.c
 * @brief   整机应用层实现：组装 BSP、状态机与调度器。
 */
#include "app.h"
#include "app_state.h"
#include "app_scheduler.h"
#include "bsp_gpio.h"
#include "bsp_time.h"
#include "bsp_pwm.h"

void App_Init(void)
{
    /* 底层外设（时钟、GPIO、TIM3 等）已由 main.c 的 CubeMX 初始化完成 */
    BSP_Time_Init();
    BSP_Gpio_Init();
    BSP_Pwm_Init();   /* 确保 PWM 通道停止，执行器安全关闭 */

    App_State_Init();
    App_Scheduler_Init();

    /* 初始化完成，进入 IDLE；不启动执行器 */
    (void)App_State_PostEvent(APP_EVENT_INIT_DONE);
}

void App_Loop(void)
{
    App_Scheduler_Run();
}

void App_Fault_Handler(void)
{
    /* 故障处理：立即停止执行器，进入 ERROR 状态 */
    (void)BSP_Pwm_Stop();
    (void)App_State_PostEvent(APP_EVENT_FAULT);
}
