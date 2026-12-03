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
    └──> Common / Config
Modules/actuator ──> Common
Control ──> 仅记录后续算法准入条件，本阶段无代码
```

依赖约定：

- `Core/`、`Drivers/` 保存 CubeMX 生成的底层代码与 HAL/CMSIS，本阶段未修改。
- 所有 HAL 外设访问集中在 `BSP/` 与生成的 `Core/` 中；上层模块（Application、Modules、Control）**禁止直接调用 HAL 外设函数**。
- `Common/` 不依赖 BSP、Application 或 HAL，可用于 PC 端测试。
- `Config/` 集中硬件与应用的参数，标明“待确认”。
- 不允许循环依赖；数据流自上而下。

## 固件启动与安全行为

- 采用 GNU ld 的 `--wrap=main`：启动文件 `startup_stm32f103xb.s` 对 `main` 的调用被重定向到 `Application/app_entry.c` 的 `__wrap_main`，因此 **`Core/Src/main.c` 保持原样、未被修改**。
- `__wrap_main` 按顺序执行：`Bsp_Board_Init()`（HAL/时钟/CubeMX 外设初始化，并停止全部 PWM）→ `App_Init()`（初始化 BSP、状态机、调度器）→ 循环执行 `App_Loop()` + `Bsp_Board_Idle()`（WFI，无 RTOS）。
- 安全行为：系统启动时执行器保持安全关闭。`Bsp_Board_Init()` 与 `App_Init()` 都会调用 `BSP_Pwm_Stop()` 确保 TIM3 四路 PWM 全部停止；第一阶段没有任何代码调用 `BSP_Pwm_Start()`，也没有启动许可来源，因此执行器不会被使能。
- 状态机为纯逻辑（`INIT / IDLE / READY / RUNNING / ERROR`），当前只影响 LED 指示，不直接使能执行器。软件关闭 PWM 不等于证明外部电路进入安全电平，仍需板上实测。

## MCU 与资源核对

- `.ioc` 器件为 `STM32F103C8T6`；CubeMX CMake 定义 `STM32F103xB`；启动文件为 `startup_stm32f103xb.s`；链接脚本 Flash 64 KB / SRAM 20 KB。三者对应 Medium-density F103x8/xB，彼此一致。
- ARM GNU 工具链目标为 Cortex-M3 Thumb（`-mcpu=cortex-m3 -mthumb`），无浮点单元。
- 当前时钟源为外部 HSE 8 MHz，PLL ×9 → SYSCLK 72 MHz（`HSE_VALUE = 8000000U`，与 `Config/hardware_config.h` 的 `HW_HSE_VALUE_HZ` 静态断言一致）。板上晶振/旁路方式尚未实测确认。
- 当前链接脚本与启动文件按型号核对一致；实际板卡型号、芯片真伪与容量仍须实物确认。
- CubeMX 的 GPIO/TIM3/UART/I2C 映射集中记录于 `Config/hardware_config.h`，标注“待确认”，非最终分配。

## 构建与验证状态

- 固件已用本地 ARM GCC 16.2.0 + CMake + Ninja 完成 Debug/Release 构建（`cmake --preset`），链接生成 `.elf`，并通过 POST_BUILD 导出 `.hex`/`.bin`。
- 链接器 `--print-memory-usage` 报告见 `BUILD_GUIDE.md`。
- PC 端 4 个测试（错误码、状态机、执行器分发、时间回绕）共 64 项断言全部通过。无真实板卡运行、逻辑分析仪、示波器或飞行测试结论。

## 第一阶段文件清单

新增（均为真实实现文件，无空占位源文件）：

```text
Application/
  app.c  app.h  app_entry.c  app_scheduler.c  app_scheduler.h  app_state.c  app_state.h
BSP/
  bsp_board/bsp_board.c  bsp_board/bsp_board.h
  bsp_gpio/bsp_gpio.c    bsp_gpio/bsp_gpio.h
  bsp_pwm/bsp_pwm.c      bsp_pwm/bsp_pwm.h
  bsp_time/bsp_time.c    bsp_time/bsp_time.h
Common/
  common_time.c  common_time.h  common_types.h  error_code.c  error_code.h
Config/
  app_config.h  hardware_config.h
Control/
  README.md
Modules/
  actuator/actuator.c  actuator/actuator.h
tests/
  CMakeLists.txt  run_tests.ps1
  test_framework.h  test_error_code.c  test_app_state.c  test_actuator.c  test_common_time.c
docs/
  ARCHITECTURE.md  MODULES.md  HARDWARE_TODO.md  BUILD_GUIDE.md
```

修改的现有文件：

- `CMakeLists.txt`：纳入用户代码与头文件路径、C11 严格模式、`--wrap=main` 入口、HEX/BIN 导出。
- `cmake/gcc-arm-none-eabi.cmake`：为 Cortex-M3 显式添加 `-mthumb`。

`Core/`、`Drivers/`、`.ioc`、生成的 `cmake/stm32cubemx/CMakeLists.txt`、启动文件与链接脚本均未修改。未执行 Git 提交、分支创建或远程推送。
