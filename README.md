# Bioinspired-Butterfly 电控工程

面向 STM32F103C8T6 核心板的裸机 C11 电控固件。主构建使用 CMake、Ninja 和 ARM GNU Toolchain，不使用 Keil。

已依据核心板原理图核实：HSE 8 MHz 晶振连接 OSC_IN/OSC_OUT（PD0/PD1）；板载 LED 为 PC13、低电平点亮；SWD 为 PA13(SWDIO)/PA14(SWCLK)；SW1 为 NRST 复位按键；LSE 32.768 kHz 晶振位于 PC14/PC15（本工程未启用 RTC，故不配置 LSE）。USART1(PA9/PA10)、I2C1(PB6/PB7)、TIM3(PA6/PA7/PB0/PB1)、USB(PA11/PA12) 及 PA15/PB15 仅引出至排针，不代表已连接传感器/执行器/外设。当前阶段不包含经硬件验证的电机/舵机闭环、传感器、遥控器或控制算法实现；`Modules/servo` 提供逻辑舵机到 TIM3 单通道的映射、每路运行状态、启停和脉宽接口。`App_Init` 在 PWM BSP 成功后调用 `ServoControl_Init`，经 `Servo_Init` 准备并停止两路，不自动启动；专用 `ServoControl` 层在安全范围已确认且收到合法 L/R/B/S 时管理预设、启动、更新、停止与失败回锁存。安全范围默认未确认，生产固件实际舵机动作保持禁用；TIM3/PSC/ARR/PA6/PA7 未改，实物舵机安全参数仍未确认。

USART2（PA2/PA3，9600 8N1）由`BSP_Uart_Init`运行：NVIC中断接收单字节到64字节环，主循环`App_Link_Poll`有界消费并镜像到USART1调试TX。当前响应为`PONG`、`ERR,COMMAND`、`ERR,PARAM`及经资源/Ticket管理的`REJECTED/ACCEPTED/STARTED/PENDING/FAILED/STOPPED/CANCELED`；旧`OK,PARSED`已不再发送。`App_Link`把L/R/B交`ServoControl`，START交`WingControl`，STOP/S先取消Wing任务再经ServoControl停两路；安全范围/预设默认关闭，L/R/B/START被明确拒绝且不改PWM，S/STOP仍尝试停两路。范围与预设启用后经各自安全门非阻塞启动，故障锁存并尽力停两路。真实蓝牙/USB-TTL/舵机动作与板级通信尚未验证。

阶段4-B新增独立USART3接收（PB11 RX/PB10 TX映射，9600 8N1）：`BSP_Jy61_Uart`只做中断单字节接收/固定环/重挂与错误锁存恢复，`Modules/jy61`纯C校验11字节0x55帧并换算三轴加速度(g)、角速度(°/s)、角度(°)，`AttitudeService`在主循环最多每轮取32字节并维护250ms三组新鲜度/超时与统计。字段、校验与来源见[`docs/JY61P_PROTOCOL.md`](docs/JY61P_PROTOCOL.md)。USART3异常不终止USART1/2；姿态数据仅可读快照，未接姿态闭环/舵机/飞控，尚未上电验证真实模块。阶段4-C另提供默认关闭的临时USART1诊断（CMake `-DJY61_DIAG_ENABLE=ON`显式开启，200ms周期基组四条完整非阻塞ASCII行（含FE/NE/ORE/PE分类及恢复统计），阶段4-E增加一次性运行期配置/首错寄存器快照和1000ms低频原始SR累计），仅用于台架观察姿态、有效/过期与错误统计，详见[`docs/JY61P_DIAGNOSTICS.md`](docs/JY61P_DIAGNOSTICS.md)。

详细架构、模块状态、待核实硬件事项和构建步骤见 [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)、[`docs/MODULES.md`](docs/MODULES.md)、[`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md)、[`docs/BUILD_GUIDE.md`](docs/BUILD_GUIDE.md)。

第一版固定预设拍翼控制已提供软件实现与主机测试：保留P/L/R/B/S，新增精确命令START/STOP；经现有ServoControl安全门与UART响应/Ticket非阻塞运行。生产默认安全禁用且`Config/wing_config.h`拍翼参数未配置，START会拒绝且不写PWM；没有MODE/PID/姿态闭环，蓝牙失联不会自动停止。详见[`docs/WING_CONTROL.md`](docs/WING_CONTROL.md)，实物参数与动作仍未确认。

TIM3当前按候选PTK 7465 MG第三方333Hz资料适配：PSC=71保持1µs计数，ARR=3002、每周期3003计数，名义333.0003Hz；PA6/PA7映射、舵机接口、WingControl的20ms固定更新节奏及全部生产安全禁用状态未改。333Hz是否适合准确舵机版本仍需厂家资料和实物验证。

当前 PC 端测试：

```powershell
cmake -S tests -B build/pc-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build/pc-tests -- -j1
ctest --test-dir build/pc-tests --output-on-failure
```

主控固件使用 `cmake --preset Debug` 与 `cmake --build --preset Debug` 构建。烧录前必须先核实板上供电与外设；当前构建成功不等于已完成硬件验证。

历史审查记录：第二轮补充了初始化错误传播、首故障记录、优先停止事件、不可由软件清除的故障锁存与执行器接口授权约束；硬件修正轮将低有效 LED 的初始化电平改为熄灭。第二阶段补齐了 PWM 预装载值与有效值的提交顺序、Servo 左右独立运行状态及 `App_Init → Servo_Init` 接入。第三阶段接入 USART2 中断接收、溢出/硬件错误锁存和主循环有界消费，运行期 UART 错误进入应用故障停机。第四阶段接入 USART1 调试发送初始化、NVIC/IRQ、非阻塞队列及主循环镜像。第五阶段为 USART2 增加共享单字节 HAL IT 引擎的 Echo 发送。第六阶段升级为有界 ASCII 文本行解析与响应。第七阶段加入专用双通道 `ServoControl` 执行管理层：安全范围默认禁用，显式确认后才把 L/R/B/S 转为 Servo 动作，使用非阻塞批量启动/自然更新轮询、目标有效性与故障状态同步；不复用通用 Actuator 单实例槽。`READY/RUNNING` 仍是软件演示状态，不代表实际动作或安全认证；安全范围未确认时生产固件不会执行运动，所有实物动作仍待后续人工授权与台架验证。

测试脚本 `powershell -File tests/run_tests.ps1` 使用 CTest 执行全部测试。USART1/USART2 初始化已改为返回 HAL 状态供应用处理；其他未改造的 CubeMX 初始化内部失败仍可能进入 Core 的 `Error_Handler()` 死循环，详见硬件待确认清单。
