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

测试覆盖：错误码、状态机 5×4 迁移矩阵/非法状态事件、首因锁存、队列满/环形边界/停止优先；时间零差/最大差/32 位回绕；调度边界/长延迟无补跑、LED 节奏；应用各阶段失败（含 Servo、USART2、USART1 调试初始化失败与运行期 UART 错误）/停止错误/调度错误传播；执行器回调表生命周期、重复注册、授权/初始化/故障约束；PWM 预装载与有效 CCR 分离、自然/强制更新、等待超时、部分启动失败回退、单通道停止失败继续处理；单路停止或启动失败时另一路 CCER/CEN/CNT 与有效脉宽保持、停止后重启不超时；舵机 LEFT/RIGHT 映射、独立运行状态、重复启停、先设脉宽再启动、停止后重启不沿用旧有效值、脉宽边界、非法编号与底层失败注入；USART2 初始化成功/MX 失败/接收挂接失败、NVIC 最后使能、单字节中断接收与重挂、任意字节原样传递、64 字节满/第 65 字节溢出、PE/NE/FE/ORE、重挂失败、Abort 及主循环 32 字节有界消费；USART1 调试初始化成功/失败、NVIC 2/0、128 字节队列 FIFO、活动暂存不被覆盖、HAL_BUSY 保留队首重试、完成回调续发、第 130 个副本 dropped、发送错误隔离及 `App_Link_Poll → BSP_DebugUart_WriteByte` 原值镜像；USART2 非阻塞发送的 128 字节 FIFO、活动字节不被覆盖、TX 完成续发、HAL_BUSY 留队首、启动 HAL_ERROR、队满 `ERR_BUSY`/NVIC 锁定、RX 硬件故障与发送并发隔离、Abort 同时取消收发及重新初始化；纯解析层的全部合法命令、LF/CRLF、空行、未知/小写、缺失/多余/非法字符参数、0/UINT32_MAX、十进制溢出、32 字符边界、第 33 字符拒绝、80+ 字节超长行、LF 后恢复、分片接收、拆开的 CR/LF、多条连续命令和零初始化/复位；App 集成验证全部响应正文与 CRLF、多条响应按序非阻塞完成、原始 RX 全量进入 USART1 调试镜像、错误行恢复、RX 硬件故障仍返回原错误。新增执行层测试覆盖生产默认安全窗口禁用、测试夹具 1200–1800 µs 边界、未设目标禁止 Start、左右独立与双侧批量预装/启动、运行中预装载、自然更新后非阻塞启动、HAL_BUSY/超时、启动/设置/停止失败、FAULTED/OFF状态真实对应、故障后拒绝运动且S仍可停止、App_Link 到假PWM的P/L/R/B/S集成以及故障不回复成功文本。所有测试使用软件替身，不链接真实 STM32 HAL；PWM 与 UART 替身只模拟所用外设语义。

## 当前构建结果

固件（Debug `-O0 -g3` / Release `-Os -g0`）：

| 配置 | Flash（含 .data 加载副本） | `.data` | 静态 `.bss` | `._user_heap_stack` | RAM 链接占用 |
| --- | --- | --- | --- | --- | --- |
| Debug，诊断默认OFF | 38228 B (58.33%) | 12 B | 2224 B | 1540 B | 3776 B (18.44%) |
| Release，诊断默认OFF | 21632 B (33.01%) | 12 B | 2216 B | 1540 B | 3768 B (18.40%) |
| Debug，`JY61_DIAG_ENABLE=ON` | 41492 B (63.31%) | 12 B | 2752 B | 1540 B | 4304 B (21.02%) |
| Release，`JY61_DIAG_ENABLE=ON` | 23588 B (35.99%) | 12 B | 2744 B | 1540 B | 4296 B (20.98%) |

上表为阶段4-D-R2修复原始HAL错误位捕获时序后的最终Debug/Release固件实测值（GCC临时构建目录分别以默认OFF和显式`-DJY61_DIAG_ENABLE=ON`全量构建生成ELF/HEX/BIN）。Flash = `.text + .rodata + .data + ...`；RAM 为 `.data`、`.bss` 和 NOLOAD `._user_heap_stack` 预留之和，不代表实测运行栈峰值。相对R4基线，四配置Flash均增加Debug128 B/Release96 B，RAM均增加8 B，来源是ISR原始ErrorCode快照值/有效位及快照保存/消费/复位代码。ON相对OFF多Flash Debug3264 B/Release1956 B、RAM均528 B。未改变链接脚本、Heap/Stack配置、UART1/2/3或TIM3硬件参数。

PC测试：**28个可执行目标、55个CTest场景、273102项断言全部通过（Debug与Release各实测一次）**。R2使`test_bsp_jy61_uart`增至1322项（相对R4+191），新增真实HAL顺序Fake下的RXNE+单独FE/NE/ORE/PE、RXNE+四错误位组合、无RXNE纯ORE回退、连续FE→NE→正常→ORE无旧快照残留、零错误码无效快照、恢复计数及错误字节仍被epoch隔离的验证；`test_jy61_diag`152项内的组合错误用例改为真实RXNE+错误流程并验证分类文本与rx_received。`test_jy61_diag_boundaries`17、disabled10、协议82、姿态293及其他阶段1/2/3旧回归保持通过（阶段3 `test_servo_command_integration`2096项、`test_response_resources`265097项等）。输出为人工可读定点格式化，测试向量为软件构造/注入，不是实物抓包；尚未实机验证本修复后的错误分类、USART1诊断波形或USART3物理原因。

GNU ld 入口核验：实际链接命令包含 `-Wl,--wrap=main`，启动对象在 `bl main` 处具有 `R_ARM_THM_CALL main` 未解析重定位；最终 Debug/Release ELF 均显示该调用指向 `__wrap_main`，后者调用 `App_Init` 并按结果控制调度。`Core/Src/main.c` 的时钟配置仍由 BSP 引用。仅凭构建成功不足以确认这一关系，工具链/启动文件变更后应重新检查。

当前仓库 HAL 对合法 TIM 通道的 `HAL_TIM_PWM_Stop()` 直接返回 HAL_OK；停止失败注入验证的是 BSP 错误处理契约及后续实现变化时的行为，不是已复现的当前 HAL 停止故障。主机替身按 HAL/参考语义建模预装载、计数器、CCER/CEN 和更新事件，以验证软件期望；它不能证明真实 MCU 寄存器时序、电平和外部输出切断效果。

## 烧录前提醒

当前构建成功**不等于**硬件验证通过。烧录前必须核实板上 HSE 晶振、供电、外设引脚（见 `HARDWARE_TODO.md`）；执行器在上电时应保持安全关闭，未经启动许可不得使能。
