/**
 * @file    app_config.h
 * @brief   应用层配置参数。
 *          集中管理主循环节拍、状态机周期、LED 刷新周期等。
 *          均为纯逻辑参数，不涉及具体硬件。
 */
#ifndef APP_CONFIG_H
#define APP_CONFIG_H

/** 主循环最小节拍（毫秒），即 App_Scheduler 的最小调度粒度 */
#define APP_SCHED_TICK_MS       (1U)

/** 状态机更新周期（毫秒） */
#define APP_STATE_PERIOD_MS     (10U)

/** 按键扫描周期（毫秒） */
#define APP_KEY_SCAN_PERIOD_MS  (10U)

/** 非阻塞按键稳定时间；软件假设，需实物验证（不代表执行器授权）。 */
#define APP_KEY_DEBOUNCE_MS     (30U)

/** LED 刷新周期（毫秒） */
#define APP_LED_PERIOD_MS       (10U)

/** 待机（IDLE）状态心跳闪烁半周期（毫秒） */
#define APP_LED_HEARTBEAT_MS    (500U)

/** 错误状态 LED 快速闪烁半周期（毫秒） */
#define APP_LED_FAULT_MS        (100U)

#endif /* APP_CONFIG_H */
