# 独立双舵机蓝牙台架测试构建（默认关闭）

## 定位与安全依据

`SERVO_BENCH_TEST_BUILD=ON`是仅供台架验证既有L/R/B命令的独立固件模式，不是正式
生产固件，也不是飞翼或自动测试程序。它只把两个人工确认的数值传给主固件目标：

| CMake输入（无默认值） | 映射 | 含义 |
| --- | --- | --- |
| `SERVO_BENCH_SAFETY_MIN_US` | `SERVO_SAFETY_MIN_PULSE_US` | 当前台架、两路共用的已验证安全下限（µs） |
| `SERVO_BENCH_SAFETY_MAX_US` | `SERVO_SAFETY_MAX_PULSE_US` | 当前台架、两路共用的已验证安全上限（µs） |

同时由实验模式置`SERVO_SAFETY_RANGE_ENABLED=1`、
`WING_PRESET_CONFIGURED=0`。**不预填任何数值**：缺任一输入、非纯十进制数字或
范围无效就拒绝配置/编译。500–2500µs商品范围、1500µs中位、主机测试范围都不能
作为真实输入。两路共用同一对范围；如果真实左右允许范围不同，只能填经实测的
保守交集，或另行设计分路范围，不能把任一路不安全值纳入。

正式`Config/servo_safety_config.h`、`Config/wing_config.h`保持原件及禁用默认。
本模式与`SERVO_CENTER_LAB_BUILD`、`WING_RESTRICTED_TRIAL_BUILD`互斥；默认
Debug/Release缓存不得传此选项。不要复用其他模式构建目录。

## 构建方式

在授权取得真实台架安全范围后，使用全新独立目录：

```powershell
cmake -S D:\Butterfly\Bioinspired-Butterfly `
  -B D:\Butterfly\servo-bench-test\Debug `
  -G 'MinGW Makefiles' `
  -DCMAKE_TOOLCHAIN_FILE=D:\Butterfly\Bioinspired-Butterfly\cmake\gcc-arm-none-eabi.cmake `
  -DCMAKE_BUILD_TYPE=Debug `
  -DSERVO_BENCH_TEST_BUILD=ON `
  -DSERVO_BENCH_SAFETY_MIN_US=<已实测确认的下限> `
  -DSERVO_BENCH_SAFETY_MAX_US=<已实测确认的上限>
cmake --build D:\Butterfly\servo-bench-test\Debug --parallel 1
```

`<...>`是占位符，不是数值示例；当前仓库没有已通过实物确认的范围，因此未生成
可交付的已使能台架镜像。启用时只编译`Application/servo_bench_test_guard.c`
护栏；它静态断言安全范围有效且≤3002、Wing预设及全部Wing参数关闭、名义333Hz
设置保持、无其他实验/试运行标记。实际预处理宏仍须从编译命令核对。

## 手机命令格式与行为

USART2 PA3 RX/PA2 TX，9600 8N1无硬件流控；手机通过JDY-31透明透传。每条命令
为大写ASCII、参数直接跟字母、无空格，以`\n`或`\r\n`结束（单发`\r`不结束）；
`L`/`R`/`B`的参数为无符号十进制微秒整数。既有命令及响应不增加、不改名：

| 输入 | 台架构建行为 |
| --- | --- |
| `P\n`或`P\r\n` | PING，回`PONG\r\n`，不改PWM |
| `L<v>\n`/`L<v>\r\n` | 仅左PA6：`ServoControl_Execute`先检查共用安全范围，SetTarget仅写预装载，再非阻塞启动左路；成功回`STARTED,<id>`，后续同左更新可回`ACCEPTED,<id>` |
| `R<v>\n`/`R<v>\r\n` | 仅右PA7；左路已运行时若需等待自然更新可先回`PENDING,<id>`，完成后回`STARTED,<id>`；另一路状态保持不变 |
| `B<v>\n`/`B<v>\r\n` | 两路同一目标；两路都OFF时一次批量启动并回`STARTED,<id>`；已有输出运行时按既有非阻塞规则|
| `S\n`或`STOP\n`（允许`\r\n`） | 先`WingControl_Stop`（当前无任务），再`ServoControl_StopAll`；成功`STOPPED,<id>\r\n`，硬件失败`FAILED,<id>,<reason>\r\n`并锁存故障 |
| `START\n` | Wing预设配置为0，仍`REJECTED,<id>,UNCONFIGURED\r\n`，不启动自动拍翼 |

范围是闭区间：等于已验证MIN或MAX的目标可接受；低于MIN、高于MAX、0、定时器
窗口外均拒绝为`OUT_OF_RANGE`且不写目标。缺参数/非数字/溢出为`ERR,PARAM`，
未知、小写、空格、非法字符为`ERR,COMMAND`。所有目标与启动都经既有
`App_Link→ServoControl→Servo→BSP`，不直接调用底层Servo绕过安全门。注意启用
安全窗后既有L/R/B按原语义接受窗内任意值；台架操作者必须只输入已验证过的目标。

## 非自动序列与断连限制

- 本模式没有扫描、自动递增、定时换目标、Wing控制或任何新后台任务。每次目标写
  只由收到的一条L/R/B触发；`ServoControl_Poll`只完成已收到请求的启动等待，不会
  产生新目标。START始终被Wing门拒绝。
- 每个已接受L/R/B是**保持式输出**：保持最后目标直到下一条命令、S/STOP、检测到
  的故障或断电。**蓝牙断连本身不产生新目标，但也不会自动停止最后输出**；没有
  失联心跳/超时。断连后PWM可继续以最后脉宽输出，必须用物理断电或可靠STOP/
  S（若链路仍可用）停止。不可把它当自动扫描或具备失联保护。
- P不改变输出；STOP/S在正常路径清CCR/关闭两路，若HAL Stop失败会报错并锁存，
  软件无法保证真实外部断电。没有过流、温度、位置反馈或限位开关。

## 主机验证

`tests/test_servo_bench_mode.c`是仅主机测试目标，使用明显人工的范围
1300..1700µs验证闭区间、L/R独立、B双路、非阻塞第二路、空闲保持、越界不写、
STOP清除、启动失败与停止失败；夹具值不用于任何生产或实验固件产物。完整主机
回归另保留P/L/R/B/S响应/Ticket/异常测试。实物前仍须限流、卸载、独立急停并
验证实际波形/机械/供电；这些结构与主机测试不能证明真实台架安全。
