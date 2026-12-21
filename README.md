# Bioinspired-Butterfly 电控工程

面向 STM32F103C8T6 核心板的裸机 C11 电控固件。主构建使用 CMake、Ninja 和 ARM GNU Toolchain，不使用 Keil。

已依据核心板原理图核实：HSE 8 MHz 晶振连接 OSC_IN/OSC_OUT（PD0/PD1）；板载 LED 为 PC13、低电平点亮；SWD 为 PA13(SWDIO)/PA14(SWCLK)；SW1 为 NRST 复位按键；LSE 32.768 kHz 晶振位于 PC14/PC15（本工程未启用 RTC，故不配置 LSE）。USART1(PA9/PA10)、I2C1(PB6/PB7)、TIM3(PA6/PA7/PB0/PB1)、USB(PA11/PA12) 及 PA15/PB15 仅引出至排针，不代表已连接传感器/执行器/外设。当前阶段不包含经硬件验证的电机/舵机闭环、传感器、遥控器或控制算法实现；`Modules/servo` 提供逻辑舵机到 TIM3 单通道的映射、每路运行状态、启停和脉宽接口。`App_Init` 在 PWM BSP 成功后调用 `Servo_Init` 准备接口并停止两路，但绝不自动启动；调度器仍不启动、不周期改变舵机脉宽，舵机参数也未确认。

详细架构、模块状态、待核实硬件事项和构建步骤见 [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)、[`docs/MODULES.md`](docs/MODULES.md)、[`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md)、[`docs/BUILD_GUIDE.md`](docs/BUILD_GUIDE.md)。

当前 PC 端测试：

```powershell
cmake -S tests -B build/pc-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build/pc-tests -- -j1
ctest --test-dir build/pc-tests --output-on-failure
```

主控固件使用 `cmake --preset Debug` 与 `cmake --build --preset Debug` 构建。烧录前必须先核实板上供电与外设；当前构建成功不等于已完成硬件验证。

历史审查记录：第二轮补充了初始化错误传播、首故障记录、优先停止事件、不可由软件清除的故障锁存与执行器接口授权约束；硬件修正轮将低有效 LED 的初始化电平改为熄灭。第二阶段补齐了 PWM 预装载值与有效值的提交顺序、Servo 左右独立运行状态及 `App_Init → Servo_Init` 接入。`READY/RUNNING` 仍是软件演示状态，不代表实际动作或使能许可；应用没有执行器授权来源，也没有注册/使能具体执行器驱动；调度器没有调用 `Servo_Start` 或设置脉宽，实际启动仍需外部显式请求。

测试脚本 `powershell -File tests/run_tests.ps1` 使用 CTest 执行全部测试。生成的 CubeMX 初始化内部失败仍可能进入 Core 的 `Error_Handler()` 死循环，详见硬件待确认清单。
