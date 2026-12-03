# 第二轮独立审查与针对性修复报告

日期：2026-12-03。依据：本地实际源码、Git 本地历史、真实编译/链接与主机测试。没有访问 GitHub，没有硬件操作，没有提交或推送。

## 1. 工作区确认

- 工作区：`D:\Butterfly\Bioinspired-Butterfly`。
- 分支：`main`；HEAD：`22eb769504cc8d28c6ced85a8d7c0c38eb48a0a5`，与要求一致。
- 修改前：`git status --short` 无输出，工作树/暂存区干净；分支显示 `main...origin/main`。
- 已执行 `git log -5 --oneline`，本地只有四条提交：`22eb769`、`58c6b22`、`2b8a99b`、`9350645`。
- `git remote -v`：origin fetch/push 均为 `https://github.com/1Cookie-1/Bioinspired-Butterfly.git`。仅查看配置，未联网确认远程最新状态。
- `git merge-base --is-ancestor <指定提交> HEAD` 返回 0。没有拉取、切换、重置或创建/删除分支，没有覆盖用户修改。

## 2. 独立审查结果

| 问题 | 程度 | 根因与事实判断 | 本轮结果 |
| --- | --- | --- | --- |
| 应用初始化错误丢失，失败后仍调度 | 高 | `App_Init` 返回 void，忽略 GPIO/PWM 返回值；入口板级失败后仍无条件调用 Loop；真实问题。时间初始化原本是 void 空实现，不能称为忽略其返回值 | 统一返回码，明确依赖顺序，失败锁存并阻止正常调度 |
| ERROR 缺少故障来源/首因记录，Init 可清除锁存 | 高 | 原 ERROR 迁移已锁存，但 `App_State_Init` 无条件重置，FAULT 事件没有原因字段；真实问题 | 同步记录来源和错误码；首因不覆盖，普通事件/重复初始化不能清除，仅 MCU 复位 |
| 满队列可能丢失 FAULT/STOP，调用方忽略队列/迁移错误 | 高 | 所有事件共用容量 8 FIFO，满时 ERR_BUSY；故障处理/调度器忽略返回；真实问题 | FAULT 直接锁存；STOP 独立优先标志并清旧队列；调度错误上传 |
| 按键机械抖动可能重复请求 | 中 | 原逻辑只有边沿检测。启动时已有初始电平采样，不应误报为完全未处理启动状态 | 增加 30 ms 非阻塞稳定判定；启动先稳定释放，每次释放只允许一次按下；软件测试通过 |
| 执行器缺少授权/初始化/故障约束 | 高（接口风险） | 原 Enable 仅检查注册和回调便调用；尚无真实驱动，不是已发生硬件事故 | 默认不授权，初始化成功且无故障才可 Enable；应用无授权来源 |
| 驱动描述结构生命周期与重复注册不明确 | 高（接口风险） | 注册保存外部指针，局部结构退出后可能悬空；重复注册直接替换；真实问题 | 复制结构体到静态表；拒绝重复注册 ERR_BUSY；回调代码/config 生命周期契约写明 |
| PWM 部分启动失败无关闭回退；未就绪句柄可被停止路径访问 | 高（潜在输出路径） | HAL Start 可因通道状态失败；原 Start 直接返回。早期板级失败时故障路径可使用空 TIM3 句柄；真实问题 | 部分启动失败尝试全停；句柄/时钟检查后才访问寄存器 |
| PWM 停止遇错误提前返回 | 防御性修复 | 旧 BSP 会提前返回，但当前 HAL 对合法通道 Stop 总返回 HAL_OK，不能声称已复现该错误 | 保持错误码且遍历全部通道/清零 CCR；替身故障注入验证 |
| 测试覆盖退步，脚本漏掉时间测试 | 中 | 本地上一提交的 app/组合测试已删除，新 4 个目标不覆盖应用初始化/调度；脚本仅跑 3 个目标；真实问题 | 恢复 app/组合测试，新增调度/PWM 测试；脚本统一用 CTest |
| ARM 编译参数重复 | 低 | 工具链文件多次读取时向 CMAKE_C_FLAGS 重复追加；实际 Ninja 命令可见 | 加 include guard，保持原优化选项 |
| 生成代码内部失败不能上传首因 | 高，保留限制 | `SystemClock_Config`/`MX_*_Init` 为 void，内部失败进入 Core Error_Handler 关中断死循环 | 记录，不修改生成代码；仍不能保证该路径统一停机/原因记录 |

没有发现 `Common_Time_ElapsedMs` 无符号差值算法错误；它要求两次实际观测间隔小于 2^32 ms。原调度器本来就没有积压补跑，本轮保留并增加测试。`--wrap=main`、xB 启动族与 C8 链接容量经实际检查没有发现不一致。未把 PB15 软件有效电平、PC13 极性或 TIM3 宏当作实物接线证据。

## 3. 修改清单

| 文件 | 修改原因与内容 | 接口变化 |
| --- | --- | --- |
| `Application/app.c`、`app.h`、`app_entry.c` | App_Init 统一调用板级初始化；PWM 安全检查优先；逐阶段错误传播；成功同步进入 IDLE；失败仅空闲等待；故障先记录首因，再停驱动/PWM，另存首个停止错误 | Init/Loop 返回 ErrorCode_e；Fault_Handler 增加来源/错误码；新增 GetStopError |
| `Application/app_state.c`、`app_state.h` | 首因锁存、重复 Init 不重置；FAULT 不入队，STOP 独立优先；非法状态兜底/显式无效迁移 | 新增故障类型/读取/锁存接口；STOP 在 INIT/IDLE 幂等；故障与停止投递语义明确 |
| `Application/app_scheduler.c`、`app_scheduler.h` | 状态/按键错误上传；30 ms 稳定判定、启动释放门控、单次按下；统一初始化时间戳；Run 检查初始化 | Init 返回 ErrorCode_e；Run 可返回具体错误 |
| `BSP/bsp_board/bsp_board.c`、`bsp_board.h` | TIM3 初始化返回后立即停 PWM，再继续 USART；说明 void 生成函数限制 | 签名不变，调用者改为 App_Init |
| `BSP/bsp_pwm/bsp_pwm.c`、`bsp_pwm.h` | 未就绪保护、部分启动失败回退、停止失败继续全部处理/清零 CCR | 签名不变；未就绪返回 ERR_INVALID_STATE |
| `BSP/bsp_time/bsp_time.c`、`bsp_time.h` | 与应用错误传播契约一致；当前实现仍为 HAL 已启动时间基准的包装 | Init 由 void 改为 ErrorCode_e，当前返回 ERR_OK，不检测实际时钟 |
| `Config/app_config.h`、`hardware_config.h` | 新增 30 ms 软件消抖参数；补充 PB15 外部上下拉待确认说明 | 无硬件参数/映射变化 |
| `Modules/actuator/actuator.c`、`actuator.h` | 复制回调表，拒绝替换；授权、初始化和故障检查；回调失败锁存并尽力全停；停止允许初始化前/故障后调用 | 新增授权/故障锁存/查询 API；重复注册 ERR_BUSY；未初始化或未授权 Enable 返回 ERR_INVALID_STATE |
| `cmake/gcc-arm-none-eabi.cmake` | include_guard 防止编译参数重复追加 | 无源文件/硬件配置变化 |
| `tests/CMakeLists.txt`、`run_tests.ps1`、`test_framework.h` | 注册全部场景；CTest 为脚本唯一执行清单；主机 GCC 警告视为错误；整数断言采用 int64 避免 Windows long 截断 | 脚本新增 Generator/BuildDir/Configuration 参数 |
| `tests/test_app_state.c`、`test_actuator.c`、`test_common_time.c` | 保留已有有效行为覆盖，补充故障/队列/授权/生命周期/边界；合法 STOP 语义按新契约测试 | 不删除测试目标或降低断言要求 |
| 新增 `tests/test_app.c`、`test_app_scheduler.c`、`test_bsp_pwm.c`、`test_common_and_app.c`、`tests/fakes/stm32f1xx_hal.h`、`tim.h` | 失败注入、调度与消抖、PWM 假 HAL、真实应用模块组合测试 | 替身只用于测试；没有新固件源文件 |
| `README.md`、`docs/ARCHITECTURE.md`、`MODULES.md`、`HARDWARE_TODO.md`、`BUILD_GUIDE.md`、本报告 | 同步行为、阶段、构建步骤、资源口径与未解决限制 | 无运行接口变化 |

状态机测试为注入内存异常而直接包含实现文件，仅该目标使用；不向固件暴露可清故障或任意设状态 API。故障场景以不同测试进程模拟独立上电，避免运行时复位后门。没有 RTOS、动态内存、阻塞按键延时或具体电机/舵机实现。

## 4. 测试结果

本机工具：CMake 4.5.0、Ninja 1.13.2、ARM GCC 16.2.0、GNU ld 2.47.20260726；主机 MinGW GCC 16.2.0。未跳过编译器探测，也没有因生成器挂起而宣称失败。

| 项目 | 实际执行 | 结果 |
| --- | --- | --- |
| STM32 Debug | `cmake --preset Debug`；`cmake --build --preset Debug`，并重新执行 `--fresh` 配置 | 通过；ELF/HEX/BIN/map 生成 |
| STM32 Release | `cmake --preset Release`；`cmake --build --preset Release`，并重新执行 `--fresh` 配置 | 通过；ELF/HEX/BIN/map 生成 |
| PC 构建 | `cmake -S tests -B build/pc-tests -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Debug`；`cmake --build build/pc-tests -- -j1` | 8 个可执行目标通过；-Wall -Wextra -Werror |
| CTest | `ctest --test-dir build/pc-tests --output-on-failure` | 30/30 场景，766 项断言，0 失败 |
| PowerShell | `powershell -NoProfile -ExecutionPolicy Bypass -File tests/run_tests.ps1` | 配置/构建/同一 30 个 CTest 场景通过 |
| Diff/边界 | `git diff --check`；受保护路径 Diff；实际 compile_commands/link/objdump 检查 | 无空白错误；受保护路径未改；37 个固件编译单元无重复 |

开发过程中发生一次新调度测试链接失败：`undefined reference to App_State_LatchFault`。根因是测试替身漏实现新增状态接口，属于测试代码问题，补全替身并增加错误传播断言后重建通过。原错误已记录于 `build/review/initial-test-link-failure.txt`。最终无代码构建失败。PowerShell 5 的 stderr 合并曾把 CMake 的正常 `Build type:` 消息包装成 NativeCommandError 显示，命令退出码仍为 0；最终使用正常命令/独立输出捕获重新核验。

覆盖包括初始化顺序及 board/PWM/time/GPIO/scheduler/状态入队/状态迁移失败，初始化前故障、首因与停止错误独立保存、失败后不调度；完整状态事件矩阵、队列满/环绕/抢占；未授权/未初始化/空回调/重复注册/局部回调表/驱动失败；时间零差/最大差/回绕；周期边界/长延迟无补跑；按键抖动/长按/释放门控/消抖回绕；PWM 未就绪/部分启动回退/单通道停止失败继续处理。

启动核验不仅依赖构建成功：实际 Ninja 链接命令含 `--wrap=main`；启动对象 `2e: R_ARM_THM_CALL main` 为未解析引用。最终 Debug `0x08002262` 调用 `0x080024f0 <__wrap_main>`；Release `0x0800145e` 调用 `0x080015cc <__wrap_main>`。检查过包装入口调用 App_Init、按结果进入循环与原 main.c 时钟函数被 BSP 引用的关系。原启动文件和链接脚本均未改变。

完整链接命令、反汇编和节大小输出保留在 `build/review/`；CTest 每项断言输出在 `build/pc-tests/Testing/Temporary/LastTest.log`。这些是本机生成证据，不应当作目标板运行证据。

## 5. 资源占用

| 配置 | Flash | .data | .bss | Heap 最小预留 | Stack 最小预留 | RAM 链接占用 |
| --- | --- | --- | --- | --- | --- | --- |
| Debug | 11732 B / 65536 B（17.90%） | 12 B | 368 B | 512 B | 1024 B | 1920 B / 20480 B（9.38%） |
| Release | 6960 B / 65536 B（10.62%） | 12 B | 360 B | 512 B | 1024 B | 1912 B / 20480 B（9.34%） |

口径：Flash 包含向量、代码、只读数据、初始化数组及 .data 的加载副本；ELF 调试信息不计入 Flash。RAM = `.data + .bss + ._user_heap_stack`，后者为 512+1024+4 字节对齐，共 1540 B。静态变量占用分别为 380 B / 372 B。链接预留不是实测运行栈峰值，未测量中断嵌套/未来任务的栈裕度；没有把全部剩余 RAM 视作已验证可用。未改变 Heap/Stack 或容量配置。

## 6. 未解决问题

1. **生成代码错误传播边界**：Core 内部初始化死循环不能经现有 void API 上传原因或进入统一停机；严格限制下记录保留。若第一阶段验收要求覆盖所有底层初始化失败，该项仍阻止完整验收，需要人工决定后续生成代码错误钩子/生成策略。
2. **硬件尚未到货**：PC13 极性、PB15 极性/外部上下拉、8 MHz HSE 实际器件、72 MHz/SysTick、TIM3 四路网络及停止电平、USART1/I2C1 电气连接和速率均未实测。宏不代表接线证明；按键消抖无法修复浮空输入。
3. **执行器仅通用接口**：没有真实驱动、型号、许可来源或硬件关断方案；不能据此进入带载动作、飞行或安全认证阶段。驱动回调必须遵守不在 init 输出、stop 幂等及配置生命周期契约。
4. **软件边界**：主循环单上下文，非 ISR/线程安全；没有持久化故障日志；故障原因只保存到 MCU 复位；故障后不运行正常调度器/不承诺 LED 闪烁。未来模块调用状态/执行器接口必须检查返回值并保留统一应用故障边界。
5. **仍待硬件测试**：真实按键效果、PWM/HAL 寄存器时序、上电/复位瞬态、外部驱动停止、时钟故障和运行栈峰值。没有实现或验证传感器、遥控、控制算法、舵机/电机或实际动作。

## 7. Git Diff

- 29 个已有文件修改，7 个新增文件，共 36 个文件；没有删除文件。
- 新增：4 个测试源文件、2 个假 HAL 头文件、本文档。完整列表见第 3 节。
- 完整本地 Diff（包含未跟踪新增文件）：`build/review/round2-local.diff`；统计与文件列表：`build/review/diff-stat.txt`。
- 导出使用只读 `git diff` 与针对新文件的 `git diff --no-index`，未暂存文件。`git diff` 默认不会包含未跟踪文件，审查应使用上述完整导出或同时查看新增文件。
- 关键变化：错误传播/失败调度门控、首因及停止错误分离、关键事件优先、按键稳定判定、执行器约束、测试恢复、文档纠正。没有修改 Core、Drivers、`.ioc`、生成 CMake、引脚/时钟/映射、启动文件或链接脚本，没有修改其他项目。

## 8. 最终结论

- **可以保留现有架构**：分层、静态状态机、Super Loop 与 BSP 适合第一阶段；没有必要大规模重构。
- **已修复本轮授权范围内确认的软件缺陷**，真实 Debug/Release/主机测试通过，可作为待人工复核的软件骨架版本。
- **仍有一个严格错误处理验收缺口**：CubeMX 初始化内部 Error_Handler 路径无法统一传播/记录，不能把“所有初始化失败均已处理”作为结论。
- **可以进入下一阶段的软件设计与硬件资料确认**；进入真实驱动接入/带载动作前，须解决上述错误钩子策略、取得硬件资料并验证实际关断和授权链路。PC 通过不能替代硬件验证。
- **修改保留本地，停止工作等待人工复核；未提交、未推送、未烧录。**
