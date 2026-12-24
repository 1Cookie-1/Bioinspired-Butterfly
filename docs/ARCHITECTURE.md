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
Application/app_link ──> Modules/response/response_resources（主循环资源状态机，无ISR调用者）
Application/app_link ──> Modules/servo_control ──> Modules/servo ──> BSP/bsp_pwm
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
- `__wrap_main` 调用 `App_Init()`：状态机冷启动 → `Bsp_Board_Init()`（HAL/时钟/生成外设初始化，TIM3就绪后立即停止PWM）→ PWM停止检查 → `ServoControl_Init`（内部调用`Servo_Init`，只停止/准备CH1/CH2，不启动）→ `WingControl_Init` → `BSP_Uart_Init` → `BSP_DebugUart_Init` → 时间/GPIO → 调度器 → INIT_DONE进入IDLE。`App_Loop`先`ServoControl_Poll`推进非阻塞启动并检查故障，再`WingControl_Poll`推进固定预设，再调度器、`App_Link_Poll`（推进UART TX、有界消费RX；原始字节进USART1调试并解析；P回PONG；L/R/B交ServoControl，START交WingControl经安全门调用ServoControl，STOP/S先取消Wing任务再StopAll；动作结果由资源/Ticket回复）；默认禁用安全门/预设时START和L/R/B被拒且不启动，S/STOP仍尝试停两路。执行层硬件失败进入APP_FAULT_SERVO_EXEC故障边界。
- 故障先保存来源和原始错误码，再撤销执行器许可、调用 `ServoControl_HandleFault` 经 Servo 尝试停两路并同步每路状态、停止 PWM，最后 `BSP_Uart_Abort` 同时取消 USART2 接收/响应发送。停止错误另存 `App_GetStopError()`，不覆盖首因。PWM 单通道停止失败仍尝试其余通道并清零全部 CCR；未初始化的 TIM3 不访问寄存器。
- 阶段3起 `App_Link` 通过 `ResponseResources`先准入再执行：L/R/B同步结果按真实Servo返回映射为REJECTED/ACCEPTED/STARTED/FAILED，异步等待为PENDING后唯一终态；B是单事务；S永远尝试StopAll，旧pending先转CANCELED，新结果用独立E槽。响应只经整帧接口入USART2，BSP ACCEPTED后保存Ticket且不提前释放；COMPLETE或Abort使Ticket INVALID后才归还资源；NO_SPACE原帧重试，START_FAILED进入故障收尾。普通资源不足继续有界消费RX、丢弃可选回复或在调用Servo前静默丢动作，不长期禁NVIC。Servo故障仍先硬件停机，再最多 `APP_LINK_FAULT_DRAIN_BUDGET` 次主循环泵送关键终态，超预算/错误即Abort；这是有界迭代非实时期限保证。无ACK，饱和或断链时手机可能UNKNOWN。`Modules/protocol`仍只解析，不访问Servo/PWM；默认安全范围仍禁用。专用执行层不向通用Actuator注册；状态机命令仍不使能舵机。
- 状态机为纯逻辑（`INIT / IDLE / READY / RUNNING / ERROR`），当前只影响 LED 指示，不直接使能执行器。软件关闭 PWM 不等于证明外部电路进入安全电平，仍需板上实测。
- 状态机普通队列容量 8。FAULT 同步锁存，不入队；STOP 清空旧事件并设置独立优先标志，停止处理前拒绝新的普通事件。INIT/IDLE 的 STOP 幂等，ERROR 不受普通事件影响。无效参数报错；非法迁移返回错误，由调度器/应用转入故障停机；非法状态直接锁存。
- `App_State_Init()` 重复调用不会复位状态/首因；`App_Init()` 成功后重复调用为幂等，失败后不可恢复。唯一恢复路径是 MCU 复位（重新初始化静态存储）；没有运行时清故障 API。
- 状态机启动/停止请求需由后续确认的遥控或授权来源投递，本阶段无触发源，状态只影响 LED 指示。周期任务每轮最多执行一次，长时间延迟不积压补跑；两次观测实际间隔须小于 2^32 ms。
- 状态机、ServoControl、Servo、执行器、UART 缓冲消费与解析仅主循环上下文使用，无并发命令执行；BSP PWM 的自然更新等待被拆为 TryStart/`ServoControl_Poll`，不在主循环忙等。USART ISR 不调用执行层/Servo。FAULT 事件的停止调用由当次/下一次 `App_Loop()` 故障边界执行；实际停止效果仍需硬件确认。故障后正常调度停止，未承诺故障 LED 持续闪烁。
- 限制：USART1/USART2 初始化已返回状态；其他生成的 `SystemClock_Config()`/`MX_*_Init()` 仍返回 void，内部失败会进入 Core `Error_Handler()` 死循环，不能返回应用首因，不将该情况当作已覆盖的正常错误传播。

## MCU 与资源核对

- `.ioc` 器件为 `STM32F103C8T6`；CubeMX CMake 定义 `STM32F103xB`；启动文件为 `startup_stm32f103xb.s`；链接脚本 Flash 64 KB / SRAM 20 KB。三者对应 Medium-density F103x8/xB，彼此一致。
- ARM GNU 工具链目标为 Cortex-M3 Thumb（`-mcpu=cortex-m3 -mthumb`），无浮点单元。
- 当前时钟源为外部 HSE 8 MHz，PLL ×9 → SYSCLK 72 MHz（`HSE_VALUE = 8000000U`，与 `Config/hardware_config.h` 的 `HW_HSE_VALUE_HZ` 静态断言一致）。板上晶振已按原理图确认；旁路方式与实际频率尚未实测。核心板另有 LSE 32.768 kHz 晶振位于 PC14/PC15，本工程未启用 RTC，故不配置 LSE。
- 当前链接脚本与启动文件按型号核对一致；实际板卡型号、芯片真伪与容量仍须实物确认。
- CubeMX的GPIO/TIM3映射集中记录于`Config/hardware_config.h`；`.ioc`保留USART1/2/3。USART2（PA2/PA3，9600 8N1，RX与响应TX共用优先级1/0）由`BSP_Uart_Init`初始化；USART1（PA9/PA10，115200 8N1）由`BSP_DebugUart_Init`作调试发送。USART3（PB10/PB11 AF，RX PB11、TX PB10，9600 8N1，优先级3/0）由`BSP_Jy61_Uart_Init`在应用初始化中启用接收；HAL全局回调只新增`huart3→JY BSP`分派，USART1/2分支不变。I2C HAL与PB6/PB7复用未启用。实际接线、模块默认配置与电平未实测；协议来源见[`JY61P_PROTOCOL.md`](JY61P_PROTOCOL.md)。

## 构建与验证状态

- 固件用本地 ARM GCC 16.2.0 + CMake 完成 Debug/Release 全量构建，链接生成 `.elf`，并通过 POST_BUILD 导出 `.hex`/`.bin`；第七阶段实测值见 `BUILD_GUIDE.md`。
- 链接器 `--print-memory-usage` 报告见 `BUILD_GUIDE.md`。
- PC端29个可执行目标/56场景，包含阶段4-E运行期配置/首错现场/原始SR计数与无DR只读getter测试、阶段4-D-R2按真实HAL顺序在重挂前快照FE/NE/ORE/PE的RXNE+错误/组合/回退/无残留测试，阶段4-D分类/回绕/四行边界、阶段4-C开关诊断、R2严格127项预算、R1 epoch/PRIMASK/跨断点、阶段4-B协议/BSP/姿态及阶段1/2/3旧回归。仍全部使用主机替身；无真实HAL、JY61P实物通信或实物安全结论。
- 阶段4-C增加默认关闭的`jy61_diag`独立诊断：仅在显式编译开启时由App_Loop在姿态Poll后调用，通过既有AttitudeService快照/统计与USART1整帧非阻塞调试TX输出。无新ISR/无阻塞等待；默认固件的诊断符号被裁剪、Flash/RAM与R2一致。开启构建的资源与限制见[`JY61P_DIAGNOSTICS.md`](JY61P_DIAGNOSTICS.md)，诊断文本不进入USART2蓝牙协议。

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
  servo_control/servo_control.c  servo_control/servo_control.h
tests/
  CMakeLists.txt  run_tests.ps1
  test_framework.h  test_error_code.c  test_app_state.c  test_actuator.c  test_common_time.c
  test_app.c  test_app_scheduler.c  test_app_link.c  test_bsp_pwm.c  test_bsp_uart.c  test_bsp_uart_frame.c  test_response_resources.c  test_uart_debug.c  test_uart_echo.c  test_command_parser.c  test_app_protocol.c  test_servo.c  test_servo_control.c  test_servo_command_integration.c  test_common_and_app.c
  fakes/stm32f1xx_hal.h  fakes/pwm_hal_fake.c  fakes/uart_hal_fake.c  fakes/tim.h  fakes/usart.h
docs/
  ARCHITECTURE.md  MODULES.md  HARDWARE_TODO.md  BUILD_GUIDE.md
```

修改的现有文件：

- `CMakeLists.txt`：纳入用户代码与头文件路径、C11 严格模式、`--wrap=main` 入口、HEX/BIN 导出。
- `cmake/gcc-arm-none-eabi.cmake`：Cortex-M3 Thumb 参数，增加 include guard 防止多次加载叠加参数。

后续轮次在用户代码中增加舵机与 UART 模块；第三阶段使 `MX_USART2_UART_Init` 返回 HAL 状态并添加 USART2 IRQHandler；第四阶段同样使 `MX_USART1_UART_Init` 返回 HAL 状态、添加 USART1 IRQHandler/USART1 调试发送；第五阶段在现有 UART BSP 内增加 USART2 Echo 非阻塞发送并继续复用原 USART2 IRQHandler；第六阶段新增纯逻辑 `Modules/protocol` 有界解析层，将应用层原样 Echo 改为文本指令响应，未改变 UART BSP、`.ioc`、引脚、波特率或外设参数。NVIC 由 BSP 运行时管理。HAL/CMSIS 库本体、启动文件与链接脚本始终未修改。未执行 Git 提交、分支创建或远程推送。

第一版固定预设拍翼软件增加`Application/wing_control.*`与`Config/wing_config.h`（生产全为未配置哨兵）。App_Link保留P/L/R/B/S并新增精确START/STOP；START经ServoControl安全门预设初始左右目标后沿用非阻塞启动，等待启动期间不更新周期目标；仅双路RUNNING且PendingMask==0后锚定时间推进，uint32回绕安全，每Poll至多两次ServoControl_SetTarget写预装载。STOP/S先WingControl_Stop清任务再原StopAll，App故障边界先取消任务；不接JY61P、无MODE/PID、无失联心跳。详见[`WING_CONTROL.md`](WING_CONTROL.md)。

阶段24仅将TIM3频率候选项调整为第三方资料标注的333Hz：PSC71保持1µs计数，ARR3002周期3003计数，名义333.0003Hz。PWM Fake保留3.003ms周期的小数余数；Wing保持20ms更新间隔与三角算法，不启用生产参数/安全门，PA6/PA7和其他外设不变。候选频率仍待厂家与实物验证。
