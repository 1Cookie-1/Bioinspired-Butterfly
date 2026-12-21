# 模块职责与实现状态

标记：**已实现**、**仅有接口**、**待硬件确认**、**待测试**。完成目录或接口不代表驱动功能已完成。

| 层/文件 | 职责与当前行为 | 状态 |
| --- | --- | --- |
| `Core/`、`Drivers/` | CubeMX HAL/CMSIS：启动、时钟、GPIO、TIM3；`main.c` 随 `.ioc` 更新 | **已实现**（仅构建核验，硬件待测） |
| `BSP/bsp_board/` | HAL/时钟/CubeMX 外设初始化；Super Loop 的 WFI 等待；初始化后停止 PWM | **已实现**（当前工程适配，实物待确认） |
| `BSP/bsp_gpio/` | LED 开关/翻转，封装 HAL GPIO | **已实现**（LED 低电平有效，已按原理图确认） |
| `BSP/bsp_time/` | 以 HAL tick 提供毫秒时间、阻塞延时 | **已实现**（依赖 Core SysTick） |
| `BSP/bsp_pwm/` | TIM3 四通道 PWM 的停止/启动/设置脉宽；区分预装载 CCR 与有效 CCR，停止时撤销预装载，启动前提交，其他通道运行时等待自然更新而不强制 UG | **已实现**（软件替身验证；实际寄存器时序与外部关断待实物验证） |
| `Modules/actuator/` | 通用注册/分发和授权、初始化、故障约束逻辑已实现；复制回调表并拒绝替换 | 通用逻辑 **已实现**；Actuator 表尚未注册具体驱动 |
| `Modules/servo/` | 逻辑舵机 LEFT/RIGHT 映射 TIM3 CH1/CH2；每路独立运行状态，重复启动幂等且不关闭输出，停止失败保留运行状态；初始化只停止两个舵机通道 | **已实现**（PC 测试；`App_Init` 调用初始化但不启动；调度器不调用启停或写脉宽；映射与舵机参数未实物验证） |
| `Application/app_state.*` | 五状态纯逻辑状态机（固定长度事件队列；停止回 IDLE，故障锁存仅复位清除） | **已实现**（有 PC 测试） |
| `Application/app_scheduler.*` | 固定周期调度、时间回绕、无积压补跑、按状态指示 LED | **已实现**（PC 测试；状态触发源待确认） |
| `Application/app.*`、`app_entry.c` | 初始化错误传播、首因锁存、故障停止驱动/PWM、阻止失败后调度；在 PWM BSP 后调用 `Servo_Init` 并单独记录其失败 | **已实现**（PC 失败注入/组合测试；生成代码内部死循环边界仍存在） |
| `Common/common_types.h` | 通用定宽类型、毫秒时间类型 | **已实现** |
| `Common/common_time.*` | 纯逻辑毫秒时间差（自动处理 32 位回绕） | **已实现**（有 PC 测试） |
| `Common/error_code.*` | 统一错误码枚举与名称字符串 | **已实现**（有 PC 测试） |
| `Config/hardware_config.h` | MCU 时钟、LED/TIM3 引脚与外设参数集中记录（原理图已确认） | **已实现** |
| `Config/app_config.h` | 主循环节拍、状态/LED 周期 | **已实现**（后续按需调整） |
| `Modules/motor`、`sensor`、`remote`、`protocol` | 暂无具体功能，等硬件/协议资料后建立 | **未实现 / 待硬件确认** |
| `Control/`（扑翼、姿态、PID、估计） | 不虚构机械模型或控制参数，仅记录准入条件 | **未实现 / 待模型与数据** |
| `tests/` | 9 个可执行目标，覆盖应用/调度/故障传播/状态/执行器/时间/高保真 PWM 寄存器替身/舵机每路状态 | **已实现**；CTest 与 PowerShell 同一范围，实物行为 **待测试** |

## 当前安全路径

1. `App_Init()` 内调用 `Bsp_Board_Init()`；TIM3 初始化完成后立即尝试停止四路 PWM。
2. PWM/舵机接口/时间/GPIO/调度器按依赖初始化，全部成功后才同步 INIT → IDLE。`Servo_Init` 只停止并准备 CH1/CH2，失败进入统一故障处理；应用不会自动启动舵机。
3. 应用代码没有调用 `BSP_Pwm_Start()`、`BSP_Pwm_StartChannel()` 或 `Servo_Start()`，也没有启动许可来源，应用不会使能执行器；`Modules/servo` 仍只能由外部显式调用启动或写脉宽。
4. `App_Fault_Handler(source, reason)` 同步锁存首因，撤销许可并停止已注册驱动、尝试停止 PWM；保留独立停止错误。ERROR 仅 MCU 复位清除，重复 Init 不能清除。
5. 状态机当前的启动/停止仅改变 LED 指示，不影响执行器输出。
6. `Modules/servo` 的初始化只停止 CH1/CH2，不启动通道；左右舵机经逻辑编号独立操作并分别记录运行状态。重复启动已运行的一路返回成功且不访问 BSP；重复停止安全，失败不清除运行状态并可由上层重试。它不包含角度映射或摆动逻辑，`Servo_SetPulseUs` 只校验定时器比较窗口 1..`HW_PWM_TIM_PERIOD`，不采用商品页的 500–2500 µs 作为正式范围。产品参数、供电/电流、机械限位与脉宽→角度关系仍待正式数据手册和实测确认。

### PWM 预装载与有效值

- `BSP_Pwm_SetPulse` 只写 CCR 预装载值。通道运行时，由 TIM3 的下一次自然更新复制到有效寄存器；通道关闭时保持待提交，由下一次成功启动在使能输出前提交。
- 启动首路时所有输出均已禁用，BSP 才可用 `HAL_TIM_GenerateEvent(..., TIM_EVENTSOURCE_UPDATE)` 提交预装载；其他通道运行时只观察 UIF、等待自然更新，不写 EGR，因此不重置其他通道的计数相位或提前提交其待用值。等待两个标称周期加 1 ms 超时，失败返回 `ERR_TIMEOUT` 且不使能目标通道。
- 停止时 HAL 先清除该通道输出使能。停止最后一路后无输出使能，才可强制更新并把零值变为有效值；仍有其他通道运行时只写零预装载，由自然更新撤销有效值。旧有效值可在禁用通道的影子寄存器中暂存，但下一次启用的目标值一定先提交，禁止用全局 UG 影响活动通道。
- 已按仓库实际 STM32F1 HAL 核对：`HAL_TIM_PWM_Stop` 清指定 `CCxE` 后调用 `__HAL_TIM_DISABLE`；该宏只有 `CCER` 中 `CCxE` 和 `CCxNE` 掩码都为 0 时才清 `CR1.CEN`（[stm32f1xx_hal_tim.h](../Drivers/STM32F1xx_HAL_Driver/Inc/stm32f1xx_hal_tim.h) 的 `__HAL_TIM_DISABLE`）。TIM3 不使用互补输出，故一路仍使能时停止另一路不会关停计数器；单路启动失败后的 `HAL_TIM_PWM_Stop` 回退同样不会关停活动通道。`HAL_TIM_PWM_Start` 的失败检查读取句柄 `ChannelState`，不是直接读 `CCER`。
- 主机替身 [tests/fakes/pwm_hal_fake.c](../tests/fakes/pwm_hal_fake.c) 同时保存预装载和有效 CCR、CCER、CEN、CNT、UIF 和通道状态；`CNT` 仅在 `CEN=1` 时推进并在更新事件归零，`HAL_TIM_PWM_Stop` 按上述实际 HAL 条件决定是否清 `CEN`。它分别记录强制与自然更新，是软件时序模型，不代替真实 HAL/示波器验证。

这条软件路径没有执行器反馈、没有冗余硬件切断电路，不应作为飞行安全或硬件安全认证依据。

执行器驱动契约：`init` 不得启动输出；`stop` 必须支持初始化前调用和重复调用；回调代码须在注册后保持有效。驱动如保存 `cfg`，应自行保证配置生命周期。初始化/使能/目标设置/停止回调报错时锁存执行器首因并尽力停止全部已注册驱动；不存在自动重试启动或自动清故障。

`Modules/servo` 目前未注册为 Actuator 驱动：现有注册表每种类型只允许一个驱动，无法直接表达左右两个独立舵机；纳入统一执行器接口的方式需在确认控制与授权需求后另行设计。
