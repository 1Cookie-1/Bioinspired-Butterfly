# 工程架构

本文记录第一阶段固件骨架。标记含义：**已实现**表示有代码且通过当前适用的软件检查；**仅有接口**表示尚无具体硬件实现；**待硬件确认**表示配置来源仅为当前 CubeMX 工程或设计假设；**待测试**表示仍需补充相应验证。PC 测试不代表目标板测试。

## 分层与依赖

```text
Application → BSP → Core / Drivers
Application → Common / Config
Modules/actuator → Common
Control → 仅记录后续算法准入条件，目前没有算法代码
```

依赖约定：Core 保存 CubeMX 代码；HAL 访问集中在 BSP 和生成的 Core 中；上层模块不直接引用 HAL；Common 不依赖 BSP、Application 或 HAL。未来 Application 组合 Modules 与 Control，具体模块驱动通过 BSP 访问硬件；算法不依赖 BSP/HAL。当前通用 actuator 未绑定到应用，也没有具体驱动。Control 目录只保存有实际维护作用的准入说明，不创建空算法文件。

## 固件启动与安全行为

GNU ld 的 `--wrap=main` 把启动文件 `startup_stm32f103xb.s` 对 `main` 的调用重定向到用户维护的 `Application/app_entry.c`。这样保持 CubeMX 的 `Core/Src/main.c` 不变，但不是可直接应用于任意链接器的标准入口机制；若未来更换工具链，应另行选择 CubeMX 用户代码区接入方式或受控生成策略。

入口按当前生成代码初始化 HAL、时钟、GPIO、I2C、TIM3、PWM 关闭和 USART1，然后调用 `App_Init()` 并运行无 RTOS 的 Super Loop。`App_Loop()` 每 10 ms 检查一次状态并用 `WFI` 等待中断。第一阶段没有执行器就绪检查或外部许可源，`App_ExecutionPermitted()` 固定返回 false，PREPARE/START 不能使应用进入 READY/RUNNING。主循环反复要求 BSP 关闭 TIM3 四个 PWM 通道。软件关闭 PWM 不等于证明任何未知外部电路进入安全电平；仍需板上测量。

状态机具有 INIT、IDLE、READY、RUNNING 和 ERROR 状态。纯状态机允许测试有许可时的转换，但生产应用当前永不提供许可；错误状态只能由系统复位清除。Stop 和 Fault 尽力关闭 PWM。

## MCU 与资源核对

- `.ioc` 的器件为 STM32F103C8T6；CubeMX CMake 定义 `STM32F103xB`；启动文件是 `startup_stm32f103xb.s`；链接脚本给出 Flash 64 KB、SRAM 20 KB。该组合对应 Medium-density F103x8/xB，彼此一致。
- GNU ARM 工具链目标为 Cortex-M3 Thumb (`-mcpu=cortex-m3 -mthumb`)；不配置浮点单元。
- CubeMX 当前时钟源为外部 HSE，代码使用 PLL ×9，HAL 配置的 HSE_VALUE 为 8 MHz，故目标 SYSCLK 为 72 MHz。当前工程资料支持这一计算，板上晶振/时钟旁路方式尚未检查。
- 当前链接脚本与启动文件按指定型号核对，但实际板卡型号、芯片真伪及容量仍须实物确认。
- CubeMX GPIO/TIM/UART/I2C 映射集中记录于 `Config/hardware_config.h`。记录不代表最终接线或用途，未做重新分配。

## 构建与验证状态

当前已用本地 ARM GCC、CMake、Ninja 完成 Debug/Release ELF 链接和 HEX/BIN 导出，并运行 6 项 PC 测试。链接器及 `arm-none-eabi-size` 报告列于 `BUILD_GUIDE.md`。无真实板卡运行、逻辑分析仪、示波器或飞行测试结论。详细模块完工标记见 `MODULES.md`；待处理硬件问题见 `HARDWARE_TODO.md`。

## 第一阶段实际文件清单

新增文件如下（`*.c/*.h` 在此均展开为真实文件；没有空占位源文件）：

```text
Application/
  app.c
  app.h
  app_entry.c
  app_scheduler.c
  app_scheduler.h
  app_state.c
  app_state.h
BSP/
  bsp_board/bsp_board.c
  bsp_board/bsp_board.h
  bsp_pwm/bsp_pwm.c
  bsp_pwm/bsp_pwm.h
  bsp_time/bsp_time.c
  bsp_time/bsp_time.h
Common/
  common_time.c
  common_time.h
  common_types.h
  error_code.h
Config/
  app_config.h
  hardware_config.h
Control/
  README.md
Modules/
  actuator/actuator.c
  actuator/actuator.h
tests/
  CMakeLists.txt
  test_actuator.c
  test_app.c
  test_common_and_app.c
docs/
  ARCHITECTURE.md
  BUILD_GUIDE.md
  HARDWARE_TODO.md
  MODULES.md
```

共新增 30 个文件，修改现有 3 个文件：

- `CMakeLists.txt`：将用户代码纳入固件、用户头文件路径、C11、应用入口包装和 HEX/BIN 导出。
- `cmake/gcc-arm-none-eabi.cmake`：为 Cortex-M3 明确添加 `-mthumb`。
- `README.md`：新增中文工程入口说明、文档链接和构建指引。

Core、Drivers、`.ioc`、生成的 `cmake/stm32cubemx/CMakeLists.txt`、启动文件和链接脚本未修改。原有未跟踪的 `_probe.txt` 未修改或纳入工程；没有执行 Git 提交、分支创建或远程推送。构建生成文件仅在当前仓库已忽略的 `build/` 中。
