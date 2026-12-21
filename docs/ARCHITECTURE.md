# 工程架构

本文记录第一阶段固件骨架的架构。标记含义：

- **已实现**：有代码且通过当前软件检查（编译/PC 测试）。
- **仅有接口**：只有接口定义，尚无具体硬件实现。
- **待硬件确认**：配置来源仅为当前 CubeMX 工程或设计假设，需实物确认。
- **待测试**：尚未补充相应验证。

> PC 测试通过不代表目标板（STM32F103C8T6）真实硬件验证通过。

## 分层与依赖

```text
Application ──> BSP ──> Core / Drivers (HAL)
    │            │
    └──> Modules / Common / Config
Modules/actuator ──> Common
Modules/servo ──> BSP/bsp_pwm
Application/app_link ──> Modules/protocol/command_parser（纯逻辑，无 HAL）
Application/app_link ──> BSP/bsp_uart ──> USART2 RX/TX 中断 / USART1 调试 TX 中断
Control ──> 仅记录后续算法准入条件，本阶段无代码
```

依赖约定：

- `Core/`、`Drivers/` 保存 CubeMX 生成的底层代码与 HAL/CMSIS；为让初始化失败可上报，`MX_USART1_UART_Init`/`MX_USART2_UART_Init` 改为返回 HAL 状态且不在内部死循环，外设参数未改。`USART1_IRQHandler`/`USART2_IRQHandler` 位于 USER CODE 区域并只转发各自 BSP。USART1/2 的 NVIC 优先级和使能由 BSP 运行时代码负责，`.ioc` 不勾选对应全局中断，避免重复生成中断符号。
- 所有 HAL 外设访问集中在 `BSP/` 与生成的 `Core/` 中；上层模块（Application、Modules、Control）**禁止直接调用 HAL 外设函数**。
- `Common/` 不依赖 BSP、Application 或 HAL，可用于 PC 端测试。
- `Config/` 集中硬件与应用的参数，标明“待确认”。
- 不允许循环依赖；数据流自上而下。

## 固件启动与安全行为

- 采用 GNU ld 的 `--wrap=main`：启动文件 `startup_stm32f103xb.s` 对 `main` 的调用被重定向到 `Application/app_entry.c` 的 `__wrap_main`，因此无需改写 `main` 入口；`main.c` 仅随 `.ioc` 更新外设初始化列表。
- `__wrap_main` 调用 `App_Init()`：状态机冷启动 → `Bsp_Board_Init()`（HAL/时钟/生成外设初始化，TIM3 就绪后立即停止 PWM）→ PWM 停止检查 → `Servo_Init`（只停止并准备 CH1/CH2，不启动）→ `BSP_Uart_Init`（调用 USART2 生成配置、挂接单字节中断接收、准备响应发送队列、最后使能 NVIC）→ `BSP_DebugUart_Init`（调用 USART1 生成配置、运行时配置并最后使能 NVIC，仅发送）→ 时间/GPIO 软件接口 → 调度器 → 同步 INIT_DONE 进入 IDLE。成功后循环 `App_Loop()`（调度器 → 推进两个发送队列 → 有界消费蓝牙字节 → 原始字节复制到 USART1 调试队列并喂入有界文本行解析器；仅 LF 成行后把 ASCII 响应排入原 USART2 非阻塞发送队列 → `Bsp_Board_Idle()` WFI）。任一步返回失败时锁存故障，入口只等待，不运行正常调度器。
- 故障先保存来源和原始错误码，再撤销执行器许可、遍历已注册停止回调并停止 PWM，最后调用 `BSP_Uart_Abort` 同时取消 USART2 接收/Echo 发送。停止错误另存 `App_GetStopError()`，不覆盖首因。PWM 单通道停止失败仍尝试其余通道并清零全部 CCR；未初始化的 TIM3 不访问寄存器。
- 应用初始化调用 `Servo_Init()`、`BSP_Uart_Init()`、`BSP_DebugUart_Init()`，失败分别以 `APP_FAULT_SERVO_INIT`、`APP_FAULT_UART_INIT`、`APP_FAULT_DEBUG_INIT` 进入同一故障边界；主循环从链路取得运行时 USART2 RX 或响应 TX 错误以 `APP_FAULT_UART` 锁存。响应发送队列满锁存 `ERR_BUSY`，发送失败锁存 `ERR_HW_FAULT`，不会静默丢响应字节后继续声称已回复。调试发送的运行期错误独立锁存在调试 BSP，不阻断 USART2 或舵机路径。`Modules/protocol` 只把行解析为命令意图/数值或错误，不调用 Servo、Actuator、PWM，不迁移 App 状态；`OK,PARSED` 不代表任何执行成功。应用仍没有调用 `BSP_Pwm_Start()`、`BSP_Pwm_StartChannel()` 或 `Servo_Start()`，也未授予执行器许可。`Actuator_Enable()` 要求已注册、成功初始化、明确授权、无锁存故障且有停止回调。注册表复制回调描述结构，拒绝重复注册；Actuator 表仍只有通用接口逻辑，未注册具体驱动。`Modules/servo` 已接入 `App_Init`，但调度器不启动也不更新舵机。
- 状态机为纯逻辑（`INIT / IDLE / READY / RUNNING / ERROR`），当前只影响 LED 指示，不直接使能执行器。软件关闭 PWM 不等于证明外部电路进入安全电平，仍需板上实测。
- 状态机普通队列容量 8。FAULT 同步锁存，不入队；STOP 清空旧事件并设置独立优先标志，停止处理前拒绝新的普通事件。INIT/IDLE 的 STOP 幂等，ERROR 不受普通事件影响。无效参数报错；非法迁移返回错误，由调度器/应用转入故障停机；非法状态直接锁存。
- `App_State_Init()` 重复调用不会复位状态/首因；`App_Init()` 成功后重复调用为幂等，失败后不可恢复。唯一恢复路径是 MCU 复位（重新初始化静态存储）；没有运行时清故障 API。
- 状态机启动/停止请求需由后续确认的遥控或授权来源投递，本阶段无触发源，状态只影响 LED 指示。周期任务每轮最多执行一次，长时间延迟不积压补跑；两次观测实际间隔须小于 2^32 ms。
- 状态机、舵机、执行器、UART 缓冲消费与命令解析仅用于主循环上下文。USART2 ISR 是 RX 环唯一生产者，主循环是唯一消费者，交接使用 volatile 索引和 volatile 元素；USART2/1 的发送 ISR 仅由 HAL 状态机装载/完成单字节并更新各自 busy/completed 等状态，不访问 RX 环、不调用解析器、状态机、Servo、Actuator 或 App_Link。两个发送环的 head/tail/count/dropped 只由主循环读写，HAL 只从各自静态单字节暂存发送；解析器的静态行缓冲也只由主循环按实际 RX 字节逐一推进，不在 ISR/中断中执行。USART2 的 TXE/TC 与 RXNE 共用原 USART2 IRQ，NVIC 仍为 1/0。FAULT 事件的停止调用由当次/下一次 `App_Loop()` 故障边界执行；要求同步发起停机的调用方应使用 `App_Fault_Handler(source, reason)`，实际停止效果仍需硬件确认。故障后入口停止正常调度，未承诺故障 LED 持续闪烁。
- 限制：USART1/USART2 初始化已返回状态；其他生成的 `SystemClock_Config()`/`MX_*_Init()` 仍返回 void，内部失败会进入 Core `Error_Handler()` 死循环，不能返回应用首因，不将该情况当作已覆盖的正常错误传播。

## MCU 与资源核对

- `.ioc` 器件为 `STM32F103C8T6`；CubeMX CMake 定义 `STM32F103xB`；启动文件为 `startup_stm32f103xb.s`；链接脚本 Flash 64 KB / SRAM 20 KB。三者对应 Medium-density F103x8/xB，彼此一致。
- ARM GNU 工具链目标为 Cortex-M3 Thumb（`-mcpu=cortex-m3 -mthumb`），无浮点单元。
- 当前时钟源为外部 HSE 8 MHz，PLL ×9 → SYSCLK 72 MHz（`HSE_VALUE = 8000000U`，与 `Config/hardware_config.h` 的 `HW_HSE_VALUE_HZ` 静态断言一致）。板上晶振已按原理图确认；旁路方式与实际频率尚未实测。核心板另有 LSE 32.768 kHz 晶振位于 PC14/PC15，本工程未启用 RTC，故不配置 LSE。
- 当前链接脚本与启动文件按型号核对一致；实际板卡型号、芯片真伪与容量仍须实物确认。
- CubeMX 的 GPIO/TIM3 映射集中记录于 `Config/hardware_config.h`；当前 `.ioc` 与生成代码保留 USART1/2/3。USART2（PA2/PA3，9600 8N1，RX 与响应 TX 中断共用优先级 1/0）由 `BSP_Uart_Init` 实际初始化；USART1（PA9/PA10，115200 8N1）由 `BSP_DebugUart_Init` 实际初始化为调试发送口。USART3 仍未进入用户启动链，I2C HAL 模块未启用。排针引出的引脚不代表已连接外设。

## 构建与验证状态

- 固件用本地 ARM GCC 16.2.0 + CMake 完成 Debug/Release 全量构建，链接生成 `.elf`，并通过 POST_BUILD 导出 `.hex`/`.bin`；第六阶段实测值见 `BUILD_GUIDE.md`。
- 链接器 `--print-memory-usage` 报告见 `BUILD_GUIDE.md`。
- PC 端 15 个可执行测试目标，覆盖错误码、状态机全迁移矩阵/队列、执行器约束、时间边界、应用失败注入、调度器/LED 刷新、PWM/舵机、USART2 初始化/中断接收/错误/溢出、USART1 非阻塞发送/队列/BUSY/失败、主循环镜像、USART2 非阻塞发送 FIFO/BUSY/队满/发送错误/并发 RX 故障、有界 ASCII 解析及 App 响应集成组合路径。最新数量及实测资源见 `BUILD_GUIDE.md`。不链接真实 HAL；无真实板卡、蓝牙模块、USB-TTL、逻辑分析仪或飞行测试结论。

## 当前文件清单

以下为当前实现文件清单（第一阶段骨架 + 舵机 + 蓝牙接收基础；均为真实实现文件，无空占位源文件）：

```text
Application/
  app.c  app.h  app_entry.c  app_link.c  app_link.h  app_scheduler.c  app_scheduler.h  app_state.c  app_state.h
BSP/
  bsp_board/bsp_board.c  bsp_board/bsp_board.h
  bsp_gpio/bsp_gpio.c    bsp_gpio/bsp_gpio.h
  bsp_pwm/bsp_pwm.c      bsp_pwm/bsp_pwm.h
  bsp_time/bsp_time.c    bsp_time/bsp_time.h
  bsp_uart/bsp_uart.c    bsp_uart/bsp_uart.h
Common/
  common_time.c  common_time.h  common_types.h  error_code.c  error_code.h
Config/
  app_config.h  hardware_config.h
Control/
  README.md
Modules/
  actuator/actuator.c  actuator/actuator.h
  protocol/command_parser.c  protocol/command_parser.h
  servo/servo.c        servo/servo.h
tests/
  CMakeLists.txt  run_tests.ps1
  test_framework.h  test_error_code.c  test_app_state.c  test_actuator.c  test_common_time.c
  test_app.c  test_app_scheduler.c  test_app_link.c  test_bsp_pwm.c  test_bsp_uart.c  test_uart_debug.c  test_uart_echo.c  test_command_parser.c  test_app_protocol.c  test_servo.c  test_common_and_app.c
  fakes/stm32f1xx_hal.h  fakes/pwm_hal_fake.c  fakes/uart_hal_fake.c  fakes/tim.h  fakes/usart.h
docs/
  ARCHITECTURE.md  MODULES.md  HARDWARE_TODO.md  BUILD_GUIDE.md
```

修改的现有文件：

- `CMakeLists.txt`：纳入用户代码与头文件路径、C11 严格模式、`--wrap=main` 入口、HEX/BIN 导出。
- `cmake/gcc-arm-none-eabi.cmake`：Cortex-M3 Thumb 参数，增加 include guard 防止多次加载叠加参数。

后续轮次在用户代码中增加舵机与 UART 模块；第三阶段使 `MX_USART2_UART_Init` 返回 HAL 状态并添加 USART2 IRQHandler；第四阶段同样使 `MX_USART1_UART_Init` 返回 HAL 状态、添加 USART1 IRQHandler/USART1 调试发送；第五阶段在现有 UART BSP 内增加 USART2 Echo 非阻塞发送并继续复用原 USART2 IRQHandler；第六阶段新增纯逻辑 `Modules/protocol` 有界解析层，将应用层原样 Echo 改为文本指令响应，未改变 UART BSP、`.ioc`、引脚、波特率或外设参数。NVIC 由 BSP 运行时管理。HAL/CMSIS 库本体、启动文件与链接脚本始终未修改。未执行 Git 提交、分支创建或远程推送。
