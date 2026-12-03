# 模块职责与实现状态

标记：**已实现**、**仅有接口**、**待硬件确认**、**待测试**。完成目录或接口不代表驱动功能已完成。

| 层/文件 | 职责与当前行为 | 状态 |
| --- | --- | --- |
| `Core/`、`Drivers/` | 原 CubeMX HAL/CMSIS 启动、时钟、GPIO、I2C、TIM3、USART1 配置；此次未修改 | **已实现**（仅构建核验，硬件待测） |
| `BSP/bsp_board/` | HAL/时钟及当前已配置外设初始化，Super Loop 的 WFI 等待 | **已实现**（当前工程适配，实物待确认） |
| `BSP/bsp_time/` | 以 HAL tick 提供毫秒时间 | **已实现**（依赖 Core SysTick） |
| `BSP/bsp_pwm/` | 幂等停止当前 TIM3 四通道，CCR 清零并更新寄存器；没有启动或目标值接口 | **已实现**（只覆盖软件 PWM 停止；外部电路安全待验证） |
| `Modules/actuator/` | 驱动回调表、通用执行器生命周期、授权门控、停止与故障锁存 | **仅有通用接口**；用虚拟驱动进行 PC 逻辑测试；无实际执行器驱动 |
| `Application/app_state.*` | 五状态、许可门控、故障锁存的纯逻辑状态机 | **已实现**（有 PC 测试） |
| `Application/app_scheduler.*` | 固定周期、无动态分配、延时不积压的非阻塞检查节拍 | **已实现**（10 ms 为软件检查周期，不是控制参数；有 PC 测试） |
| `Application/app.*`、`app_entry.c` | 固件入口、Super Loop、显式状态请求、故障停 PWM | **已实现**（生产许可永久关闭，尚未接入实际应用任务） |
| `Common/common_types.h`、`error_code.h`、`common_time.*` | 标准定宽类型、时间差和共享错误码 | **已实现**（时间回绕逻辑有 PC 测试） |
| `Config/hardware_config.h` | MCU、内存、当前引脚表的待核对记录；集中标示资源未确认 | **待硬件确认** |
| `Config/app_config.h` | Super Loop 状态检查间隔 | **已实现**；以后按测量需求重新评估 |
| `Modules/motor`、`servo`、`sensor`、`remote`、`protocol` | 暂无具体功能；等待硬件和协议资料后再建立必要模块 | **未实现 / 待硬件确认** |
| `Control`（扑翼、姿态、PID、估计） | 不创建虚构控制参数或机械模型 | **未实现 / 待模型与数据** |
| `tests/` | PC 本地 C11 测试状态机、时间节拍、执行器门控与错误，以及替换 BSP 后的应用安全行为 | 不覆盖 HAL 或实物行为；结果见 BUILD_GUIDE.md |

## 当前安全路径

1. BSP 初始化完 TIM3 后，调用唯一的 `Bsp_Pwm_DisableAll()`。
2. 应用初始化再次关闭 PWM，并进入 INIT 后的 IDLE。
3. `App_Request_Start()` 仅接受 READY 状态，且当前应用许可恒为 false，因此实际应用返回非许可结果。
4. Super Loop 在非 RUNNING 状态周期性关闭所有配置的 TIM3 PWM 通道。
5. 故障首次记录统一错误码并锁存 ERROR，随后继续尝试关闭 PWM。

这条软件路径没有读取实际钥匙开关，也没有执行器反馈或冗余切断电路，不应作为飞行安全或硬件安全认证。
