# 模块职责与实现状态

标记：**已实现**、**仅有接口**、**待硬件确认**、**待测试**。完成目录或接口不代表驱动功能已完成。

| 层/文件 | 职责与当前行为 | 状态 |
| --- | --- | --- |
| `Core/`、`Drivers/` | CubeMX HAL/CMSIS：启动、时钟、GPIO、TIM3、USART 配置；`MX_USART1/2_UART_Init` 返回 HAL 状态，`USART1_IRQHandler`/`USART2_IRQHandler` 仅转发各自 BSP；USART2 同一 HAL IRQ 处理 RX 与响应 TX；NVIC 由 BSP 运行时管理 | **已实现**（构建核验；USART1 输出、USART2 实物收发待测） |
| `BSP/bsp_board/` | HAL/时钟/CubeMX 外设初始化；Super Loop 的 WFI 等待；初始化后停止 PWM | **已实现**（当前工程适配，实物待确认） |
| `BSP/bsp_gpio/` | LED 开关/翻转，封装 HAL GPIO | **已实现**（LED 低电平有效，已按原理图确认） |
| `BSP/bsp_time/` | 以 HAL tick 提供毫秒时间、阻塞延时 | **已实现**（依赖 Core SysTick） |
| `BSP/bsp_pwm/` | TIM3 四通道 PWM 的停止/启动/设置脉宽；区分预装载 CCR 与有效 CCR，停止时撤销预装载，启动前提交，其他通道运行时等待自然更新而不强制 UG | **已实现**（软件替身验证；实际寄存器时序与外部关断待实物验证） |
| `BSP/bsp_uart/` | USART2 初始化/NVIC/RX 中断/64 字节 RX 环与故障锁存；USART2 响应与 USART1 调试共用内部单字节 HAL IT 发送引擎，各 128 字节 TX 环、静态活动暂存、BUSY 重试、完成/错误回调；USART2 满/错误进入生产故障，调试满/错误只计 dropped | **已实现**（主机替身验证；真实 USART1/USART2 中断、波形、溢出和板级收发待实测） |
| `Modules/actuator/` | 通用注册/分发和授权、初始化、故障约束逻辑已实现；复制回调表并拒绝替换 | 通用逻辑 **已实现**；Actuator 表尚未注册具体驱动 |
| `Modules/servo/` | 逻辑舵机 LEFT/RIGHT 映射 TIM3 CH1/CH2；每路独立运行状态，重复启动幂等且不关闭输出，停止失败保留运行状态；初始化只停止两个舵机通道 | **已实现**（PC 测试；`App_Init` 调用初始化但不启动；调度器不调用启停或写脉宽；映射与舵机参数未实物验证） |
| `Application/app_state.*` | 五状态纯逻辑状态机（固定长度事件队列；停止回 IDLE，故障锁存仅复位清除） | **已实现**（有 PC 测试） |
| `Application/app_scheduler.*` | 固定周期调度、时间回绕、无积压补跑、按状态指示 LED | **已实现**（PC 测试；状态触发源待确认） |
| `Application/app.*`、`app_entry.c` | 初始化错误传播、首因锁存、故障停止驱动/PWM、阻止失败后调度；在 UART BSP 后调用 `BSP_DebugUart_Init` 并单独记录 `APP_FAULT_DEBUG_INIT` | **已实现**（PC 失败注入/组合测试；其他生成代码内部死循环边界仍存在） |
| `Modules/protocol/command_parser.*` | 纯逻辑有界 ASCII 流式行解析：最多 32 命令字符，LF/CRLF、P/L/R/B/S、uint32_t 十进制检查、空/未知/多余/非法/溢出错误、超长丢弃到 LF 后恢复；只输出意图和值，无 HAL/Servo/Actuator 依赖 | **已实现并通过 PC 测试**；不执行任何舵机动作 |
| `Application/app_link.*` | 主循环侧 UART 消费：先推进 TX 队列并查锁存错误，再每轮最多取走 `APP_LINK_RX_BUDGET`=32 字节并累计诊断计数；原始字节复制到 USART1 调试队列并喂入有界解析器，仅 LF 成行时把 ASCII 响应排入 USART2 发送队列；不等待数据、不调用舵机 | **已实现**（PC 测试；响应仅确认已解析，实际驱动待后续安全层） |
| `Common/common_types.h` | 通用定宽类型、毫秒时间类型 | **已实现** |
| `Common/common_time.*` | 纯逻辑毫秒时间差（自动处理 32 位回绕） | **已实现**（有 PC 测试） |
| `Common/error_code.*` | 统一错误码枚举与名称字符串 | **已实现**（有 PC 测试） |
| `Config/hardware_config.h` | MCU 时钟、LED/TIM3 引脚与外设参数集中记录（原理图已确认） | **已实现** |
| `Config/app_config.h` | 主循环节拍、状态/LED 周期、单轮 UART 消费预算 | **已实现**（后续按需调整） |
| `Modules/motor`、`sensor`、`remote` | 暂无具体功能，等硬件/协议资料后建立 | **未实现 / 待硬件确认** |
| `Control/`（扑翼、姿态、PID、估计） | 不虚构机械模型或控制参数，仅记录准入条件 | **未实现 / 待模型与数据** |
| `tests/` | 15 个可执行目标，覆盖应用/调度/故障传播/状态/执行器/时间/PWM/舵机/USART2 接收、USART1 FIFO/BUSY/完成/队列满/错误隔离、USART2 非阻塞发送与并发故障、ASCII 解析及响应集成 | **已实现**；CTest 与 PowerShell 同一范围，实物行为 **待测试** |

## 当前安全路径

1. `App_Init()` 内调用 `Bsp_Board_Init()`；TIM3 初始化完成后立即尝试停止四路 PWM。
2. PWM/舵机接口/USART2/USART1 调试发送/时间/GPIO/调度器按依赖初始化，全部成功后才同步 INIT → IDLE。`Servo_Init` 只停止并准备 CH1/CH2；`BSP_Uart_Init` 调用已返回状态的 `MX_USART2_UART_Init`、挂接接收并准备响应发送队列；`BSP_DebugUart_Init` 调用已返回状态的 `MX_USART1_UART_Init`，配置优先级 2/0 并使能 `USART1_IRQn`。任一失败进入统一故障处理；应用不会自动启动舵机。
3. 应用代码没有调用 `BSP_Pwm_Start()`、`BSP_Pwm_StartChannel()` 或 `Servo_Start()`，也没有启动许可来源，应用不会使能执行器；`Modules/servo` 仍只能由外部显式调用启动或写脉宽。
4. `App_Fault_Handler(source, reason)` 同步锁存首因，撤销许可并停止已注册驱动、尝试停止 PWM、调用 `BSP_Uart_Abort` 同时停止 USART2 接收和响应发送；保留独立停止错误。ERROR 仅 MCU 复位清除，重复 Init 不能清除。
5. 状态机当前的启动/停止仅改变 LED 指示，不影响执行器输出；收到蓝牙字节也不会迁移状态或调用舵机。
6. `Modules/servo` 的初始化只停止 CH1/CH2，不启动通道；左右舵机经逻辑编号独立操作并分别记录运行状态。重复启动已运行的一路返回成功且不访问 BSP；重复停止安全，失败不清除运行状态并可由上层重试。它不包含角度映射或摆动逻辑，`Servo_SetPulseUs` 只校验定时器比较窗口 1..`HW_PWM_TIM_PERIOD`，不采用商品页的 500–2500 µs 作为正式范围。产品参数、供电/电流、机械限位与脉宽→角度关系仍待正式数据手册和实测确认。

### PWM 预装载与有效值

- `BSP_Pwm_SetPulse` 只写 CCR 预装载值。通道运行时，由 TIM3 的下一次自然更新复制到有效寄存器；通道关闭时保持待提交，由下一次成功启动在使能输出前提交。
- 启动首路时所有输出均已禁用，BSP 才可用 `HAL_TIM_GenerateEvent(..., TIM_EVENTSOURCE_UPDATE)` 提交预装载；其他通道运行时只观察 UIF、等待自然更新，不写 EGR，因此不重置其他通道的计数相位或提前提交其待用值。等待两个标称周期加 1 ms 超时，失败返回 `ERR_TIMEOUT` 且不使能目标通道。
- 停止时 HAL 先清除该通道输出使能。停止最后一路后无输出使能，才可强制更新并把零值变为有效值；仍有其他通道运行时只写零预装载，由自然更新撤销有效值。旧有效值可在禁用通道的影子寄存器中暂存，但下一次启用的目标值一定先提交，禁止用全局 UG 影响活动通道。
- 已按仓库实际 STM32F1 HAL 核对：`HAL_TIM_PWM_Stop` 清指定 `CCxE` 后调用 `__HAL_TIM_DISABLE`；该宏只有 `CCER` 中 `CCxE` 和 `CCxNE` 掩码都为 0 时才清 `CR1.CEN`（[stm32f1xx_hal_tim.h](../Drivers/STM32F1xx_HAL_Driver/Inc/stm32f1xx_hal_tim.h) 的 `__HAL_TIM_DISABLE`）。TIM3 不使用互补输出，故一路仍使能时停止另一路不会关停计数器；单路启动失败后的 `HAL_TIM_PWM_Stop` 回退同样不会关停活动通道。`HAL_TIM_PWM_Start` 的失败检查读取句柄 `ChannelState`，不是直接读 `CCER`。
- 主机替身 [tests/fakes/pwm_hal_fake.c](../tests/fakes/pwm_hal_fake.c) 同时保存预装载和有效 CCR、CCER、CEN、CNT、UIF 和通道状态；`CNT` 仅在 `CEN=1` 时推进并在更新事件归零，`HAL_TIM_PWM_Stop` 按上述实际 HAL 条件决定是否清 `CEN`。它分别记录强制与自然更新，是软件时序模型，不代替真实 HAL/示波器验证。

这条软件路径没有执行器反馈、没有冗余硬件切断电路，不应作为飞行安全或硬件安全认证依据。

### USART2 中断接收与主循环交接

- `BSP_Uart_Init` 先禁 USART2 NVIC、清挂起并重置内部 USART2 TX 引擎，再调用 `MX_USART2_UART_Init`（PA2/PA3、9600 8N1、TX_RX 配置未改）；成功后以 `HAL_UART_Receive_IT(&huart2, &s_rx_byte, 1)` 挂接单字节中断，最后设置优先级 1/0 并使能 `USART2_IRQn`。接收挂接失败会 `HAL_UART_DeInit` 并返回 `ERR_HW_FAULT`，供 `App_Init` 锁存 `APP_FAULT_UART_INIT`。
- `USART2_IRQHandler → BSP_Uart_IrqHandler → HAL_UART_IRQHandler`。`HAL_UART_RxCpltCallback` 只读取已收到的 `s_rx_byte`、送入 64 字节 SPSC 环形缓冲并调用 `HAL_UART_Receive_IT` 重挂下一字节；不在 ISR 内解析、迁移状态、调用 Servo 或执行命令。
- 环形缓冲数组为 64+1 槽，head 仅 ISR 写、tail 仅主循环写。满时丢弃新到字节、不覆盖未读数据，锁存 `ERR_BUSY` 并禁用 USART2 NVIC；不再重挂该字节。`HAL_UART_ErrorCallback` 将 HAL 报告的 PE/NE/FE/ORE 统一锁存为 `ERR_HW_FAULT` 并禁用 NVIC；重挂 `HAL_UART_Receive_IT` 失败同样锁存 `ERR_HW_FAULT`。首个错误不覆盖。
- `BSP_Uart_GetError` 查询锁存错误；`BSP_Uart_ReadByte` 仅主循环调用，不等待，正常取尽返回 `ERR_NOT_FOUND`，锁存错误后拒绝继续取数据。`BSP_Uart_Abort` 禁用 NVIC、调用 `HAL_UART_AbortReceive`、丢弃缓冲并可重复调用；保留错误码供诊断。
- `App_Loop` 在调度器后调用 `App_Link_Poll`，先推进 USART2 响应与 USART1 调试两个发送队列，再检查 USART2 错误，每轮最多取走 32 字节并累计诊断计数；无数据立即返回。每个成功取出的字节先原样送入 `BSP_DebugUart_WriteByte`，再喂入有界解析器；只有收到 LF 才产生响应，经 `BSP_Uart_WriteByte` 排入 USART2 并检查结果，发送错误立即返回给 App。USART2 运行期错误由 App 锁存 `APP_FAULT_UART`，停止 PWM、撤销执行器许可并 Abort USART2 收发；解析响应不调用舵机或迁移状态。
- 所有 8 位值在字节传输层都是合法载荷，但应用协议只接受指定 ASCII 行语法。无效字节不触发舵机动作，按所在位置返回 `ERR,COMMAND` 或 `ERR,PARAM`。已处理物理错误（PE/NE/FE/ORE）、重新挂接失败、RX 软件环/响应 TX 队列满和发送失败。文本指令的帧格式/解析已实现有限子集；校验、重传、超时断链及自动重同步未实现。USART1 单向原始 RX 调试输出与 USART2 响应是两条独立队列。

### 短指令解析与响应格式

- `Command_Parser_t` 由 `App_Link_Poll` 主循环持有并逐字节推进；最多保存 32 个命令字符，内部另留 1 字节给 CRLF 的可选 `\r`。`\n` 是结束符，紧邻其前的一个 `\r` 被忽略；孤立的 `\r` 属于非法字符。未到 LF 不产生响应，跨多次 Poll/多次 UART 接收的字节在同一解析上下文延续。
- 合法语法：`P`、`S` 必须单独成行；`L数字`、`R数字`、`B数字` 必须有至少一位 ASCII `0..9`，无符号十进制值必须在 `uint32_t` 范围。参数仅为存储表示范围，解析器不规定舵机行程/安全脉宽：0、1500、2500、4294967295 等合法数字都只标记语法成功，不存在“1500 已确认安全”的假设。
- 空行、未知/小写命令、`P`/`S` 后附内容、超长行（超过 32 命令字符）返回 `COMMAND_PARSE_ERR_COMMAND`；参数缺失、任意非数字（含多余分隔符、空格、符号、字母、第二个参数）或数值溢出返回 `COMMAND_PARSE_ERR_PARAM`。超长行处于 overflow 时继续忽略到 LF，LF 返回错误并清零行上下文，下一行可正常解析。
- `App_Link_Poll` 把结果映射为 ASCII：OK+PING → `PONG\r\n`；OK+LEFT/RIGHT/BOTH/STOP → `OK,PARSED\r\n`；ERR_COMMAND → `ERR,COMMAND\r\n`；ERR_PARAM → `ERR,PARAM\r\n`。响应以 CRLF 分隔；只使用现有 USART2 非阻塞 `BSP_Uart_WriteByte`/TxCplt 队列，不直接调用阻塞 HAL 或第二个接收消费者。
- **安全边界：**解析器只返回 `Command_ParseResult_t {status,id,value}`，没有执行回调；`App_Link` 只发送解析确认/错误文本，不调用 `Servo_Start`、`Servo_SetPulseUs`、`Servo_Stop`、`Actuator_*` 或 `BSP_Pwm_*`，不迁移状态机。`OK,PARSED` 不表示脉宽合法/安全、舵机已启动/停止或任何动作成功，后续执行层尚未接入。

### USART2 非阻塞发送

- `BSP_Uart_WriteByte` 仅主循环调用，将响应字节排入 128 字节 USART2 发送环（正在 HAL 发送的一字节不占队列槽）。`BSP_Uart_TxPoll` 每次最多启动一个 `HAL_UART_Transmit_IT(&huart2, &active_byte, 1)`，不等待 TXE/TC。活跃字节位于各自发送引擎的静态存储中，直到 TxCplt 前不被覆盖；后续响应内容只进入发送环。
- 发送引擎与 USART1 调试共用同一内部实现（`Bsp_UartTx_t`/`tx_enqueue`/`tx_start_next`/`tx_complete`），但 USART2 与 USART1 使用不同的 128 字节数组、活动暂存、状态、HAL handle、NVIC IRQ 和计数器。不会把协议响应与调试输出混淆或互相消耗。
- USART2 原 `USART2_IRQHandler → BSP_Uart_IrqHandler → HAL_UART_IRQHandler(&huart2)` 同时服务 RXNE 与发送 TXE/TC，不新增中断向量、不修改优先级。`HAL_UART_TxCpltCallback` 处理 `&huart2` 时清 USART2 TX busy 并增加 completed；完成中断/下一轮 SysTick 唤醒后，`App_Link_Poll` 开头的 `BSP_Uart_TxPoll` 继续发送后续响应字节。
- `HAL_BUSY` 时保留队首、清本地 busy，不计 dropped 或锁存故障，下一轮 Poll 重试；发送成功后才出队。其他 HAL 启动错误锁存 USART2 `ERR_HW_FAULT` 并禁用 USART2 NVIC，`BSP_Uart_WriteByte` 返回错误。发送环满时 `BSP_Uart_WriteByte` 返回 `ERR_BUSY`、增加 USART2 TX dropped 并锁存到 `BSP_Uart_GetError`，禁用 USART2 NVIC；不会像调试通道一样静默继续，可能使一条响应只排入部分字节后进入故障并由 Abort 丢弃。接收溢出/硬件错误也会使 USART2 发送停止，`HAL_UART_TxCpltCallback` 不做故障恢复。
- `BSP_Uart_Abort` 在 App 故障边界禁用 USART2 NVIC，并分别调用 `HAL_UART_AbortReceive`/`HAL_UART_AbortTransmit`，清零收发环与 busy；保留既有错误码供诊断。`BSP_Uart_Init` 可重新准备两方向。`BSP_Uart_GetTxCompletedCount`/`GetTxDroppedCount` 只读诊断，不作为命令确认。
- `App_Link_Poll` 在同一 RX 消费点喂 parser 并按结果排队响应，保持原 64 字节 RX 环和单消费者，不增加第二个接收消费者。发送错误是生产链路故障（App 经 `APP_FAULT_UART` 进入统一停机）；USART1 调试副本仍由独立计数和错误状态处理，不被 USART2 响应故障连带锁存。128 字节 TX 队列仍是有界的；连续请求高速突发可能使响应队列饱和并按上述策略进入故障，未实现无限缓冲或流控重传。

### USART1 调试发送（USB-TTL）

- `BSP_DebugUart_Init` 运行时禁/清 USART1 NVIC，调用已返回状态的 `MX_USART1_UART_Init`（PA9/PA10、115200、8N1、TX_RX 生成配置保持；实际调试只发送），成功后才配置优先级 2/0 并使能 `USART1_IRQn`。USART1 初始化失败返回 `ERR_HW_FAULT`，App 锁存 `APP_FAULT_DEBUG_INIT`；不启用 USART1 接收中断。
- `.ioc` 未将 USART1/USART2 全局中断勾入生成的 NVIC；优先级/使能由 BSP 运行时完成，IRQHandler 位于 USER CODE 区域，避免 CubeMX 再生成同名中断。若未来在 CubeMX 中勾选对应 NVIC，必须同时解决生成中断与手写中断重复的问题。
- `BSP_DebugUart_WriteByte` 仅在主循环调用。128 字节调试队列满、调试未初始化或调试错误已锁存时只增加 `s_debug_tx.dropped`，不返回错误；它不会影响 `App_Link_Poll` 对 USART2 字节的计数/返回值。正常入队后若发送器空闲，则复制队首到该引擎静态 `active_byte`，**先置 busy** 再调用 `HAL_UART_Transmit_IT(&huart1, &active_byte, 1)`，使 HAL 仅引用生命周期稳定的暂存；成功后出队。HAL_BUSY 时保留队首、清 busy，下一轮重试，不计入 dropped、不锁存故障；其他 HAL 错误仅锁存调试 `ERR_HW_FAULT` 并禁用 USART1 NVIC，不传入 USART2 故障。
- `BSP_DebugUart_Poll` 每次最多启动一个单字节 HAL IT，不等待 TXE/TC。`USART1_IRQHandler → BSP_DebugUart_IrqHandler → HAL_UART_IRQHandler(&huart1)`；共享 `HAL_UART_TxCpltCallback` 对 `&huart1` 分派调试通道，对 `&huart2` 分派 USART2 发送通道，各自清除 busy 并增加各自 completed。发送期间主循环新收到的蓝牙原始字节只入队，不能覆盖活动暂存。
- HAL UART 完整回调只有 `bsp_uart.c` 一处强定义：`HAL_UART_RxCpltCallback` 仅处理 USART2 接收；`HAL_UART_TxCpltCallback` 按句柄分派 USART2 响应/USART1 调试完成；`HAL_UART_ErrorCallback` 把 USART2 错误送入生产 UART 故障锁存（同时停止 USART2 发送）、把 USART1 错误隔离到调试状态。未另定义第二套同名回调。

执行器驱动契约：`init` 不得启动输出；`stop` 必须支持初始化前调用和重复调用；回调代码须在注册后保持有效。驱动如保存 `cfg`，应自行保证配置生命周期。初始化/使能/目标设置/停止回调报错时锁存执行器首因并尽力停止全部已注册驱动；不存在自动重试启动或自动清故障。

`Modules/servo` 目前未注册为 Actuator 驱动：现有注册表每种类型只允许一个驱动，无法直接表达左右两个独立舵机；纳入统一执行器接口的方式需在确认控制与授权需求后另行设计。
