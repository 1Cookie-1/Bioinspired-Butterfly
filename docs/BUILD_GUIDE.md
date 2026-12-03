# 构建与测试指南

主固件使用 CMake、Ninja 与 ARM GNU Toolchain。以下 PowerShell 命令在仓库根目录执行；ARM GNU 编译器、`arm-none-eabi-size` 和 `objcopy` 必须在 `PATH` 中。无需 Keil，也不需要联网下载测试框架。

## STM32 固件

```powershell
cmake --preset Debug
cmake --build --preset Debug
cmake --preset Release
cmake --build --preset Release
```

产物在 `build/Debug/` 或 `build/Release/` 中：`Bioinspired-Butterfly.elf`、`.hex`、`.bin`、`.map`。构建**不进行烧录**。

`CMakePresets.json` 选择 `cmake/gcc-arm-none-eabi.cmake`。工具链明确 Cortex-M3 Thumb，并启用分节、栈用量记录和 section garbage collection；根 CMake 要求 C11。目标设备宏 `STM32F103xB` 由现有 CubeMX CMake 文件定义。启动对象 `startup_stm32f103xb.s` 与 `STM32F103XX_FLASH.ld` 均按 STM32F103x8/xB 核对，链接区域为 64 KB Flash、20 KB SRAM。

根 `CMakeLists.txt` 明确列举全部新增固件 `.c` 文件、用户头文件路径、链接包装以及 HEX/BIN 导出；PC 测试源码在 `tests/CMakeLists.txt` 中显式列举。CubeMX 的来源列表保留在 `cmake/stm32cubemx/CMakeLists.txt` 中。未使用递归 glob 掩盖漏加源文件的问题。

Super Loop 通过 GNU ld 的 `--wrap=main` 从启动文件转到 `Application/app_entry.c`，保留 `Core/Src/main.c` 不变。已经用 objdump 确认 Reset_Handler 实际调用 `__wrap_main`。包装方案仅在当前 GNU Arm 链接流程中验证，不应假定保留的 ST ARM Clang 备用工具链可直接使用。重新生成 CubeMX 后需检查 startup、CMake 对象列表、链接选项和入口，并同步 `Bsp_Board_Init()` 的 MX 初始化顺序。

时钟和 MX 初始化若在生成代码内部失败，仍进入原 `Error_Handler()`（关中断并死循环）；尚未改接为 `App_Fault_Handler()`。CPU 异常处理也保留原生成行为。第一阶段不会启动 PWM，但这些早期错误路径尚无应用错误码回报或自动恢复。

## PC 单元测试

需要本机 C11 编译器、CMake 和 Ninja；测试直接复用纯逻辑源码，不链接 HAL：

```powershell
cmake -S tests -B build/pc-tests -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/pc-tests
ctest --test-dir build/pc-tests --output-on-failure
```

GNU/Clang 下使用 `-Wall -Wextra -Wpedantic -Werror`；显式启用断言，避免优化配置令 `assert` 测试失效。应用测试只替换 BSP 的时间与 PWM 关闭接口，不能证明 HAL/真实 PWM 行为。

| CTest 名称 | 覆盖内容 |
| --- | --- |
| `common_and_app_state` | 正常时间差、32 位回绕、周期边界、不积压补跑；INIT/IDLE/READY/RUNNING/ERROR 转换、显式 START、许可撤销、空指针、非法事件/状态、故障锁存 |
| `actuator_lifecycle` | 虚拟驱动初始化、缺失回调、未授权禁止使能、目标长度检查、显式使能、停止幂等、初始化/使能/目标设置/停止错误与故障锁存 |
| `app_normal` | 应用实际初始化进入 IDLE、无许可无法启动、调度周期与停止请求 |
| `app_init_failure` | 关闭接口失败导致应用初始化失败、锁存 ERROR，重复初始化不能清除故障 |
| `app_loop_failure` | 循环关闭失败导致故障、之后节拍重试关闭、故障不能由 STOP 清除 |
| `app_early_fault` | 初始化前故障、首故障保留、非法故障码处理、禁止启动 |

PID、协议解析在本阶段没有实现，因此不存在相应单元测试；不能把本测试结果描述为全控制软件验证。

## 本机实测结果与资源口径

2026-12-03 使用 ARM GNU GCC 16.2.0、本机 GCC 16.2.0、CMake 4.5.0、Ninja 1.13.2。原始工程 Debug 构建成功；实施后 Debug 和 Release 均成功生成 ELF/HEX/BIN/map。未烧录目标板。

| 构建 | Flash | Flash 占比 | SRAM 区域占用 | SRAM 占比 |
| --- | ---: | ---: | ---: | ---: |
| 原始 Debug | 8,632 B | 13.17% | 1,808 B | 8.83% |
| 第一阶段 Debug | 10,112 B | 15.43% | 1,824 B | 8.91% |
| 第一阶段 Release | 5,996 B | 9.15% | 1,824 B | 8.91% |

这些数值来自链接器 `--print-memory-usage`。Debug 相对原工程增加 Flash 1,480 B、SRAM 区域占用 16 B。

```powershell
arm-none-eabi-size build/Debug/Bioinspired-Butterfly.elf
arm-none-eabi-size -A build/Debug/Bioinspired-Butterfly.elf
```

Debug 的 `size` 汇总：text 10,100 B、data 12 B、bss 1,812 B；Release：text 5,984 B、data 12 B、bss 1,812 B。这里 `size` 的 bss 汇总**包括 NOLOAD 堆栈保留段**。按 `size -A`/map 细分：`.data` 12 B、`.bss` 272 B，即实际静态数据 284 B；`._user_heap_stack` 为 1,540 B（512 B 堆保留 + 1,024 B 栈保留 + 4 B 对齐）。总计 1,824 B。当前新增代码不使用动态分配，ELF 未引入 malloc/calloc/realloc/free 符号；保留生成的 sysmem 及链接脚本堆空间并不表示应用在使用堆。

栈峰值、ISR 嵌套和剩余 SRAM 的运行时可用性**待硬件测试**；不把链接器保留量当作完整运行时内存安全结论。actuator 在本阶段没有实际绑定，虽然其源文件编入固件目标，未引用的函数会被链接器移除，当前占用不代表未来驱动和算法加入后的占用。

PC CTest **6/6 通过**。尚无板上启动、时钟测量、功耗、PWM 电气、执行器或飞行测试结论。

## VS Code IntelliSense

仓库 `.vscode/settings.json` 指向 `build/Debug/compile_commands.json`。先执行 `cmake --preset Debug`，再打开仓库根目录作为 VS Code 工作区；C/C++ 扩展会从实际 CMake 编译命令取得 `STM32F103xB`、HAL 和 CMSIS 的宏及头文件路径。如果此前 IntelliSense 数据库已经缓存了错误配置，保存设置后运行 “C/C++: Reset IntelliSense Database”，然后重新打开对应文件。
