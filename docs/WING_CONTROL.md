# 第一版固定预设拍翼控制（软件）

## 状态与安全边界

本轮只完成可测试软件：固定预设拍翼监督器、START/STOP入口、主循环和故障清理。
**真实硬件拍翼参数与生产安全范围尚未配置，因此生产固件的START会被拒绝，不能
产生舵机动作。** 不包含MODE、PID、姿态闭环或JY61P接入，不改变TIM3、PA6/PA7、
PWM底层、Servo/ServoControl原逻辑或旧P/L/R/B/S。

`Config/wing_config.h`默认：

```text
WING_PRESET_CONFIGURED=0
PERIOD/UPDATE/RIGHT_PHASE/LEFT_MIN/LEFT_MAX/RIGHT_MIN/RIGHT_MAX均为0（未配置哨兵）
```

非零数值未作为真实参数写入生产配置。0不是中位/脉宽或频率，也不能关闭安全门。
只有测试目标通过编译定义提供人工合成参数；这些值只验证算法，不代表真实机构。
`Config/servo_safety_config.h`仍为ENABLED=0、MIN=0、MAX=0；不得用500–2500us
官方控制范围替代机械安全范围。

## TIM3候选频率与周期（阶段24）

- 当前TIM3时钟配置名义72MHz，PSC=71，计数1MHz/1µs；ARR=3002，周期3003计数，
  实际名义333.000333Hz（约3.003ms）。PA6/TIM3_CH1为左，PA7/TIM3_CH2为右；
  `Servo_SetPulseUs`及ServoControl的脉宽接口仍以1µs计数直接使用，不重写。
- 333Hz来自第三方资料中的PTK 7465 MG候选控制频率，**尚未得到厂家正式确认**。
  图片标注500–2500µs/1500µs是控制范围/中位线索，不能推出该频率下机械安全范围。
  必须等待准确型号厂家资料和限流实物波形/温升/电流验证；仍需实物验证前生产安全门
  和拍翼参数保持关闭。
- WingControl第一版固定更新下限仍20ms，不提高刷新率，不修改三角时间推进。
  PWM每3.003ms可自然更新，但Wing仍每20ms才计算并写下一组预装载，延迟Poll不补发。
- 测试PWM Fake使用1000计数/ms，3003计数周期保留自然更新后的计数余数，不用整数ms
  把周期舍入成3或4ms；BSP超时由41ms自动变为约9ms。

## 模块与调用

- `Application/wing_control.*`：OFF、START_PENDING、RUNNING、FAULTED；保存启动
  时间戳和上次更新；在固定节拍用整数三角插值计算左右目标，只调用
  `ServoControl_SetTarget/Start`和读取ServoControl状态，不访问HAL/TIM/CCR/GPIO。
- 只有安全门接受目标、左右原先均OFF且无人工动作/Pending，才预置初始左右目标。
  先经既有非阻塞启动路径启动左路，右路等待自然更新时保持START_PENDING，期间
  周期Poll不更新任何目标。两路均RUNNING且PendingMask==0后的Poll才锚定起点进入
  RUNNING。首轮响应`PENDING,<id>`，随后`STARTED,<id>`。
- RUNNING时每次Poll最多一次时间差/相位计算及两次SetTarget；仅写预装载，
  TIM3自然更新生效。第一版保持20ms更新间隔，不因候选333Hz提高刷新率；uint32
  毫秒差值支持回绕，延迟Poll不补帧。20ms是本版拍翼配置下限，不是PWM周期常量。
- `App_Loop`在ServoControl_Poll和故障检查后调用WingControl_Poll。出错时本任务
  先置FAULTED并停止后续写入；App故障边界先WingControl_Stop再走原Servo/PWM停机。
  这不改变JY61P/姿态服务或USART2接收。

## 命令与响应

P/L/R/B/S原语义保留。新增仅无参数精确行`START`、`STOP`（LF/CRLF；STARTX、start、
START空格等非法）。STOP与S映射同一停止入口。响应仍经ResponseResources和UART
Ticket整帧发送：

- 新START且安全/预设拒绝：`REJECTED,<id>,UNCONFIGURED`，无CCR/PWM启动写。
- 新START被接受：`PENDING,<id>`，然后终态`STARTED,<id>`；等待失效则现有
  `FAILED,<id>,...`路径。人工L/R/B在运行时START拒绝`REJECTED,<id>,BUSY`。
- RUNNING重复START：`ACCEPTED,<id>`，不重置起点/不重新写初始目标/不重复启动。
  START_PENDING重复START：用普通响应槽再次回`PENDING,<原id>`，不消耗第二个
  事务ID、不改任务，也不覆盖原Pending事务。
- S或STOP：先`WingControl_Stop`清任务，再原`ServoControl_StopAll`。正常回
  `STOPPED,<id>`；若取消原START pending，按既有规则原事务`CANCELED,原id`，新停止
  结果用E槽。之后任何Poll都不再写CCR。
- 故障锁存后START返回失败/拒绝，不再周期更新；只复位重新初始化可清除。

## 失联限制

没有手机链路心跳或超时检测。蓝牙断开/静默**不会自动STOP**；成功START后固定预设
会继续到STOP/S、故障或掉电。不得把本版本描述为具有失联保护。

## 主机测试与待确认

测试目标仅使用合成时间400ms、更新20ms、右路相位150ms、左右低/高端点
1320/1480、1340/1460us，以及仅测试的1200–1800us安全窗口。它们是明显人工夹具，
不是PTK 7465 MG真实规格或翼面允许范围。测试覆盖初始/周期相位、uint32回绕、
启动Pending不更新、双路Running后才更新、重复START、STOP/S运行及等待中取消、
STOP后Poll无写入、人工运行BUSY、故障后无更新、默认生产未配置/安全禁用拒绝、
旧P/L/R/B/S和非法STARTX回归。全部为主机Fake，不是舵机实物动作验证。

### 部分目标写失败补测

`test_wing_partial_target_failure`仅用测试编译参数把合成右路初始目标设在人工测试
安全窗之外（右1900..1960us、初始1945us；测试窗1200..1800us），左1320us合法。
它不修改生产配置/Fake行为，实际触发`ServoControl_SetTarget`真实策略失败：

- 直接调用探针：左SetTarget成功，左预装载1320us；右SetTarget返回
  `ERR_INVALID_PARAM`，右目标未写/仍无效；这是非致命策略拒绝，
  `ServoControl_GetFault()`仍为ERR_OK，左右均OFF输出、Pending=0。
- WingControl_Start：左写成功后右失败，立即用现有`ServoControl_StopAll`回退。
  返回ERR_INVALID_PARAM；Wing状态OFF/fault OK；两路状态OFF、target_valid=false/
  target_us=0、PendingMask=0；CCER输出关，左右预装载/有效值均0，PWM启动0次。
  后续0/20/420/UINT32_MAX等Poll返回OK且不再写目标/启动；没有遗留可执行拍翼任务。

这只证明当前主机模型下软件清理语义，不是实物舵机通道安全或真实失败注入结论。

### 启动/停止失败补测（主机）

- `test_wing_control_enabled`（206断言）新增：左路HAL PWM启动失败时Wing与ServoControl
  均FAULTED/HW_FAULT，CCER/预装载/有效值全零，后续Poll不再启动/写目标；右路在
  Pending等待后HAL启动失败时ServoControl先锁存并停两路，随后WingPoll也锁存故障，
  后续不再写；StopAll左路停止失败时Wing任务已OFF不再写，但不会伪报硬件全关，
  ServoControl故障锁存，清除注入后显式HandleFault重试可停输出。
- `test_wing_command_integration`（268断言）新增：左路启动失败START返回
  `FAILED,id,HW_FAULT`且无后续任务；右Pending后启动失败按真实AppLoop顺序先
  ServoControl故障检查/终态`FAILED,id,HW_FAULT`，App边界取消Wing任务，无后续写；
  StopAll失败STOP返回`FAILED,id,HW_FAULT`、任务仍OFF、后续Poll不写；
  重复STOP正常两次各返回STOPPED且无PWM启动。以上均停止故障注入的Fake主机路径，
  未验证真实舵机安全。

真正启用前仍需确认实际舵机型号版本、候选333Hz兼容/供电电流、机械可接受安全脉宽和
固定预设周期/幅值/相位，并进行限流台架验证。本轮未烧录，未做实物动作测试。
