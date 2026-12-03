# 模块职责与实现状态

标记：**已实现**、**仅有接口**、**待硬件确认**、**待测试**。完成目录或接口不代表驱动功能已完成。

| 层/文件 | 职责与当前行为 | 状态 |
| --- | --- | --- |
| `Core/`、`Drivers/` | 原 CubeMX HAL/CMSIS：启动、时钟、GPIO、I2C、TIM3、USART1；`main.c` 未修改 | **已实现**（仅构建核验，硬件待测） |
| `BSP/bsp_board/` | HAL/时钟/CubeMX 外设初始化；Super Loop 的 WFI 等待；初始化后停止 PWM | **已实现**（当前工程适配，实物待确认） |
| `BSP/bsp_gpio/` | LED 开关/翻转、按键读取，封装 HAL GPIO | **已实现**（LED/按键极性待确认） |
| `BSP/bsp_time/` | 以 HAL tick 提供毫秒时间、阻塞延时 | **已实现**（依赖 Core SysTick） |
| `BSP/bsp_pwm/` | TIM3 四通道 PWM 的停止（含 CCR 清零）/启动/设置脉宽（封装 HAL） | **已实现**（脉宽→执行器映射待确认，第一阶段不启动） |
| `Modules/actuator/` | 通用执行器接口：注册回调驱动、初始化/使能/停止/设目标值分发 | **仅有接口**；有 PC 测试；无具体电机/舵机驱动 |
| `Application/app_state.*` | 五状态纯逻辑状态机（固定长度事件队列；停止回 IDLE，故障锁存仅复位清除） | **已实现**（有 PC 测试） |
| `Application/app_scheduler.*` | 裸机 Super Loop 固定周期分时调度（状态/按键/LED） | **已实现**（周期为软件检查节拍，非控制参数） |
| `Application/app.*`、`app_entry.c` | 固件入口、初始化、Super Loop、故障停 PWM | **已实现**（暂无实际应用任务与启动许可） |
| `Common/common_types.h` | 通用定宽类型、毫秒时间类型 | **已实现** |
| `Common/common_time.*` | 纯逻辑毫秒时间差（自动处理 32 位回绕） | **已实现**（有 PC 测试） |
| `Common/error_code.*` | 统一错误码枚举与名称字符串 | **已实现**（有 PC 测试） |
| `Config/hardware_config.h` | MCU 时钟、当前引脚/外设参数集中记录 | **待硬件确认** |
| `Config/app_config.h` | 主循环节拍、状态/按键/LED 周期 | **已实现**（后续按需调整） |
| `Modules/motor`、`servo`、`sensor`、`remote`、`protocol` | 暂无具体功能，等硬件/协议资料后建立 | **未实现 / 待硬件确认** |
| `Control/`（扑翼、姿态、PID、估计） | 不虚构机械模型或控制参数，仅记录准入条件 | **未实现 / 待模型与数据** |
| `tests/` | PC 端测试：错误码、状态机、执行器分发、时间回绕 | 通过 64 项断言；不覆盖 HAL 与实物行为 |

## 当前安全路径

1. `Bsp_Board_Init()` 完成 TIM3 初始化后调用 `BSP_Pwm_Stop()`，停止四路 PWM。
2. `App_Init()` 再次调用 `BSP_Pwm_Stop()` 确保安全关闭，并进入 INIT → IDLE。
3. 第一阶段没有任何代码调用 `BSP_Pwm_Start()`，也没有启动许可来源，执行器不会被使能。
4. `App_Fault_Handler()` 停止 PWM 并投递故障事件，状态机进入 ERROR（锁存，仅复位可清除）。
5. 状态机当前的启动/停止仅改变 LED 指示，不影响执行器输出。

这条软件路径没有执行器反馈、没有冗余硬件切断电路，不应作为飞行安全或硬件安全认证依据。
