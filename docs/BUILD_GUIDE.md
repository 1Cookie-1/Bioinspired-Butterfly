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
```

等价的手动命令：

```powershell
cmake -S . -B build/Debug -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Debug
cmake --build build/Debug
```

产物：`Bioinspired-Butterfly.elf`、`.hex`、`.bin`、`.map`。

### 交叉编译时的编译器探测

若配置阶段卡在 `Detecting C compiler ABI info`（部分环境对 ARM 交叉编译器会在此阻塞），可跳过编译器探测：

```powershell
cmake -S . -B build/Debug -G Ninja -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake -DCMAKE_BUILD_TYPE=Debug -DCMAKE_C_COMPILER_FORCED=TRUE -DCMAKE_CXX_COMPILER_FORCED=TRUE
```

## PC 端单元测试

方式一（CMake + CTest）：

```powershell
cmake -S tests -B build/pc-tests -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/pc-tests
ctest --test-dir build/pc-tests --output-on-failure
```

方式二（脚本，使用 MinGW Makefiles）：

```powershell
pwsh -File tests/run_tests.ps1
```

测试覆盖：错误码、状态机（正常/边界/错误输入/异常状态/故障锁存）、执行器分发、时间回绕。

## 当前构建结果

固件（Debug `-O0 -g3` / Release `-Os -g0`）：

| 配置 | FLASH | RAM |
| --- | --- | --- |
| Debug | 10516 B (16.05%) | 1840 B (8.98%) |
| Release | 6148 B (9.38%) | 1840 B (8.98%) |

PC 测试：4 个测试共 64 项断言全部通过。

## 烧录前提醒

当前构建成功**不等于**硬件验证通过。烧录前必须核实板上 HSE 晶振、供电、外设引脚（见 `HARDWARE_TODO.md`）；执行器在上电时应保持安全关闭，未经启动许可不得使能。
