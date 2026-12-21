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

测试覆盖：错误码、状态机 5×4 迁移矩阵/非法状态事件、首因锁存、队列满/环形边界/停止优先；时间零差/最大差/32 位回绕；调度边界/长延迟无补跑、LED 节奏；应用各阶段失败（含 Servo、USART2、USART1 调试初始化失败与运行期 UART 错误）/停止错误/调度错误传播；执行器回调表生命周期、重复注册、授权/初始化/故障约束；PWM 预装载与有效 CCR 分离、自然/强制更新、等待超时、部分启动失败回退、单通道停止失败继续处理；单路停止或启动失败时另一路 CCER/CEN/CNT 与有效脉宽保持、停止后重启不超时；舵机 LEFT/RIGHT 映射、独立运行状态、重复启停、先设脉宽再启动、停止后重启不沿用旧有效值、脉宽边界、非法编号与底层失败注入；USART2 初始化成功/MX 失败/接收挂接失败、NVIC 最后使能、单字节中断接收与重挂、任意字节原样传递、64 字节满/第 65 字节溢出、PE/NE/FE/ORE、重挂失败、Abort 及主循环 32 字节有界消费；USART1 调试初始化成功/失败、NVIC 2/0、128 字节队列 FIFO、活动暂存不被覆盖、HAL_BUSY 保留队首重试、完成回调续发、第 130 个副本 dropped、发送错误隔离及 `App_Link_Poll → BSP_DebugUart_WriteByte` 原值镜像；USART2 非阻塞发送的 128 字节 FIFO、活动字节不被覆盖、TX 完成续发、HAL_BUSY 留队首、启动 HAL_ERROR、队满 `ERR_BUSY`/NVIC 锁定、RX 硬件故障与发送并发隔离、Abort 同时取消收发及重新初始化；纯解析层的全部合法命令、LF/CRLF、空行、未知/小写、缺失/多余/非法字符参数、0/UINT32_MAX、十进制溢出、32 字符边界、第 33 字符拒绝、80+ 字节超长行、LF 后恢复、分片接收、拆开的 CR/LF、多条连续命令和零初始化/复位；App 集成验证全部响应正文与 CRLF、多条响应按序非阻塞完成、原始 RX 全量进入 USART1 调试镜像、错误行恢复、RX 硬件故障仍返回原错误。所有测试使用软件替身，不链接真实 STM32 HAL；PWM 与 UART 替身只模拟所用外设语义。

## 当前构建结果

固件（Debug `-O0 -g3` / Release `-Os -g0`）：

| 配置 | Flash（含 .data 加载副本） | `.data` | 静态 `.bss` | `._user_heap_stack` | RAM 链接占用 |
| --- | --- | --- | --- | --- | --- |
| Debug | 18652 B (28.46%) | 12 B | 780 B | 1536 B | 2328 B (11.37%) |
| Release | 10324 B (15.75%) | 12 B | 776 B | 1540 B | 2328 B (11.37%) |

上表为 USART2 短指令解析层接入后，在仓库外临时目录用 CMake 4.5.0、MinGW Makefiles、ARM GNU GCC 16.2.0 对 Debug/Release 全量重新编译的实测值。Flash = `.text + .rodata + .data + ...` 的加载占用；RAM 链接占用为链接器输出的 `.data + .bss`（其 `.bss` 含 NOLOAD 的 `._user_heap_stack` 预留）。Heap/Stack 配置未改变，仍为 512 B / 1024 B；预留不代表实测运行栈峰值或可用于飞控的容量，不将 ELF 调试节计入 Flash。未改变链接脚本或容量配置。

PC 测试：15 个可执行目标、42 个 CTest 场景、4438 项断言全部通过（短指令协议解析阶段复验）；其中新增纯解析 `test_command_parser` 370 项和 App/UART 响应集成 `test_app_protocol` 1654 项断言；原 `test_uart_debug` 414 项、`test_bsp_uart` 250 项、`test_app_link` 36 项及 Servo/PWM/状态机/应用组合全部通过。`test_uart_echo` 保留 USART2 非阻塞发送 FIFO/BUSY/队满/错误/Abort 与直接发送 `hello` 等 286 项底层回归；旧“App_Link 原样回发”断言已被本阶段明确要求的文本解析响应取代，不再作为当前业务预期。PowerShell 脚本执行相同 42 个场景。本轮没有实物测试。

GNU ld 入口核验：实际链接命令包含 `-Wl,--wrap=main`，启动对象在 `bl main` 处具有 `R_ARM_THM_CALL main` 未解析重定位；最终 Debug/Release ELF 均显示该调用指向 `__wrap_main`，后者调用 `App_Init` 并按结果控制调度。`Core/Src/main.c` 的时钟配置仍由 BSP 引用。仅凭构建成功不足以确认这一关系，工具链/启动文件变更后应重新检查。

当前仓库 HAL 对合法 TIM 通道的 `HAL_TIM_PWM_Stop()` 直接返回 HAL_OK；停止失败注入验证的是 BSP 错误处理契约及后续实现变化时的行为，不是已复现的当前 HAL 停止故障。主机替身按 HAL/参考语义建模预装载、计数器、CCER/CEN 和更新事件，以验证软件期望；它不能证明真实 MCU 寄存器时序、电平和外部输出切断效果。

## 烧录前提醒

当前构建成功**不等于**硬件验证通过。烧录前必须核实板上 HSE 晶振、供电、外设引脚（见 `HARDWARE_TODO.md`）；执行器在上电时应保持安全关闭，未经启动许可不得使能。
