# 构建指南

本工程使用 CMake + ARM GNU Toolchain 构建 STM32F103C8T6 固件，不使用 Keil。PC 端测试使用主机 GCC。

## 工具链要求

- CMake ≥ 3.22，Ninja（或 GNU Make）。
- ARM GNU Toolchain（`arm-none-eabi-gcc`），GCC 11 及以上（链接脚本使用 `READONLY` 关键字）。
- 主机 GCC（用于 PC 端测试）。
- 将 `arm-none-eabi-` 加入 `PATH`。

本环境实测：CMake 4.5.0、Ninja 1.13.2、ARM GCC 16.2.0。

## 固件构建

预设构建（生成到仓库内 `build/<preset>`）：

```powershell
cmake --preset Debug
cmake --build --preset Debug
cmake --preset Release
cmake --build --preset Release
```

等价的手动命令：

```powershell
cmake -S . -B build/Debug -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Debug
cmake --build build/Debug
```

产物：`Bioinspired-Butterfly.elf`、`.hex`、`.bin`、`.map`。

配置探测异常时先保留 `CMakeFiles/CMakeConfigureLog.yaml`，核实编译器、生成器、子进程及环境权限，再用独立构建目录验证。不要用跳过编译器检查代替真实构建。本轮 Debug/Release 均按预设完成正常探测和链接，无需强制跳过。

## PC 端单元测试

方式一（CMake + CTest）：

```powershell
cmake -S tests -B build/pc-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug
cmake --build build/pc-tests -- -j1
ctest --test-dir build/pc-tests --output-on-failure
```

方式二（脚本，使用 MinGW Makefiles）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File tests/run_tests.ps1
```

脚本直接调用 CTest，保证与手动 CTest 范围一致，任何配置/构建/测试非零退出码均失败。PowerShell 7 环境可用 `pwsh -File tests/run_tests.ps1`。如 MinGW 不可用，使用 `-Generator Ninja -BuildDir build/pc-tests-ninja`；不同生成器使用独立构建目录。

测试覆盖：错误码、状态机 5×4 迁移矩阵、非法状态/事件、首因锁存、队列满/环形边界/停止优先；时间零差/最大差/32 位回绕；调度边界/长延迟无补跑、LED 心跳/常亮/快闪节奏；应用各阶段失败/停止错误/调度错误传播；执行器回调表生命周期、重复注册、授权/初始化/故障约束；PWM 部分启动失败回退/单通道停止失败继续处理；舵机 LEFT/RIGHT 映射、独立启停、脉宽边界、非法编号与底层失败注入；真实应用模块组合测试。所有测试使用软件替身，不链接真实 STM32 HAL；PWM 使用 tests/fakes 下的最小替身。

## 当前构建结果

固件（Debug `-O0 -g3` / Release `-Os -g0`）：

| 配置 | Flash（含 .data 加载副本） | .data | .bss | Heap / Stack 最小预留 | RAM 链接占用 |
| --- | --- | --- | --- | --- | --- |
| Debug | 9756 B (14.89%) | 12 B | 1740 B | 512 B / 1024 B | 3292 B (16.07%) |
| Release | 5796 B (8.84%) | 12 B | 1732 B | 512 B / 1024 B | 3284 B (16.04%) |

RAM 链接占用 = `.data + .bss + ._user_heap_stack`；后者是 1536 B 预留加 4 B 对齐，共 1540 B。静态变量实际占用 Debug 1752 B、Release 1744 B。预留不代表实测栈峰值或可安全用于飞控的容量；不将 ELF 的调试节大小计入 Flash。未改变链接脚本，Flash 64 KB / RAM 20 KB。CMake 4.5.0 + Ninja 1.13.2 + ARM GCC 16.2.0 已按 Debug/Release 预设重新配置并构建成功（舵机 PWM 模块轮）；`--print-memory-usage` 的 RAM 数字不含 NOLOAD 的 `._user_heap_stack`，Debug 为 1752 B、Release 为 1744 B，上表 RAM 链接占用按上述公式计算。

PC 测试：9 个可执行目标、31 个 CTest 场景全部通过（舵机 PWM 模块轮复验）；PowerShell 脚本执行相同 31 个场景。本轮没有实物测试。

GNU ld 入口核验：实际 Ninja 链接命令包含 `-Wl,--wrap=main`，启动对象在 `bl main` 处具有 `R_ARM_THM_CALL main` 未解析重定位；最终 Debug/Release ELF 均显示该调用指向 `__wrap_main`，后者调用 `App_Init` 并按结果控制调度。`Core/Src/main.c` 的时钟配置仍由 BSP 引用。仅凭构建成功不足以确认这一关系，工具链/启动文件变更后应重新检查。

当前仓库 HAL 对合法 TIM 通道的 `HAL_TIM_PWM_Stop()` 直接返回 HAL_OK；停止失败注入验证的是 BSP 错误处理契约及后续实现变化时的行为，不是已复现的当前 HAL 停止故障。主机替身不验证寄存器时序、电平和真实输出切断效果。

## 烧录前提醒

当前构建成功**不等于**硬件验证通过。烧录前必须核实板上 HSE 晶振、供电、外设引脚（见 `HARDWARE_TODO.md`）；执行器在上电时应保持安全关闭，未经启动许可不得使能。
