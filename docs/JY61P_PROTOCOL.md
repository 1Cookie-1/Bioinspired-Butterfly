# JY61P USART协议依据与驱动边界

## 来源

本文件记录实施阶段4-B时核对到的厂商公开资料，不把其他WIT型号的差异参数套用到
JY61P。网络资料是外部证据，不是对上电实物的验收。

- 厂商JY61P产品资料索引：<https://wit-motion.yuque.com/wumwnr/docs/np25sf>
  - 其中“串口协议”链接到厂商《通讯协议》：
    <https://wit-motion.yuque.com/wumwnr/ltst03/vl3tpy>（同文档分享链接为
    `https://wit-motion.yuque.com/docs/share/68d5aebd-703a-473a-836a-9bef2e5c0b4a`）。
- 厂商JY61P产品规格书：<https://wit-motion.yuque.com/wumwnr/docs/agok0k>
- 厂商模组类FAQ“串口通讯接口参数”：
  <https://wit-motion.yuque.com/wumwnr/docs/mokuailei-faq-v3>
- 对照用WIT Standard Communication Protocol：
  <https://wit-motion.gitbook.io/witmotion-sdk/wit-standard-protocol/wit-standard-communication-protocol>

产品资料页的目录直接列出JY61P产品规格书、产品资料和串口通讯协议；串口链接由厂商
站内重定向到上述《通讯协议》。核验日期为2026-12-22，网页内容可能更新。

## 明确参数与换算

| 项目 | 厂商资料 | 本项目使用 |
| --- | --- | --- |
| 接口 | 产品规格书：UART或IIC；UART 4800–230400bps，默认9600bps | 只启用USART3 UART接收；不启用I2C |
| UART帧字符 | FAQ：8数据位、1停止位、无校验 | 9600 8N1、无硬件流控 |
| 供电/电平 | 产品规格书：3.3–5V，默认5V，引脚兼容3.3V/5V | 按用户接线5V供电；MCU端3.3V逻辑；未实测 |
| 数据编码 | 《通讯协议》“协议格式”：十六进制二进制，不是ASCII；每个16位量低字节先发，按有符号int16解释 | 显式小端有符号解码 |
| 帧结构 | 0x55、TYPE、DATA1..4各低高字节、SUM，共11字节 | `JY61_FRAME_LENGTH=11` |
| 校验 | 前10字节累加和的低8位，存放于第11字节 | `uint8_t`累加并与末字节比较 |
| 0x51加速度 | Ax/Ay/Az、温度TL/TH；`raw/32768*16 g` | `acceleration_g[3]`，单位g |
| 0x52角速度 | Wx/Wy/Wz、电压Vol；`raw/32768*2000 °/s` | `angular_velocity_dps[3]`，单位°/s |
| 0x53角度 | Roll/Pitch/Yaw、V；`raw/32768*180 °` | `roll/pitch/yaw_deg`，单位° |
| 默认输出速率 | 规格书10Hz（范围0.2–200Hz）；协议RRATE默认0x0006=10Hz | 接收端兼容；未发送配置命令 |
| 上电输出 | 协议POWONSEND默认0x0001开启；规格书启动时间最大1000ms | 只监听；等待真实模块输出 |

《通讯协议》规定发送配置指令需解锁且有约10s窗口。本项目不实现配置发送，不向模块
写入波特率、输出速率、校准或保存命令。协议中其他合法类型（如0x54磁场、
0x55端口、0x59四元数等）由解析器按有效但不支持当前驱动计为unsupported，不更新
应用姿态数据，也不会永久破坏同步。

## 实现边界

- `BSP/bsp_jy61_uart`：独立USART3，128项环（一个空位，实际可存127字节），中断仅收
  单字节、写带流epoch标签的环项、重挂单字节HAL接收。错误时只关闭USART3中断，
  主循环恢复；不调用USART2的Abort/错误锁存，也不改变USART1发送。
- `Modules/jy61`：无HAL纯字节流解析，只接受校验和正确的0x51/0x52/0x53产出工程值。
- `Application/attitude_service`：单条应用快照。三组数据分别记录收帧时间，只有三组
  都在250ms设计时限内（包含边界）才`valid=true`；超时或通信错误时保留最后数值供
  诊断，但`valid=false, stale=true`。250ms/每轮32字节/重试1000ms是软件策略常量，
  不是厂商协议参数。

## 验证限制

全部测试向量由上述已确认的字段与公式构造，属于协议软件测试，不是从实际模块采集
的真实数据。尚未上电、测量逻辑电平/波特率、确认实物固件为默认配置或完成通信验证。

## 接收断点与并发策略（R1）

- 环形项含字节与该写入时刻的`data_loss_epoch`。ISR在环满丢字节、HAL接收错误或
  单字节重挂失败时递增epoch；epoch是数据流断点的显式通知。主循环检测到epoch变化
  即`Jy61_Parser_DiscardPartial`放弃不完整候选并清除三组新鲜度，不把断点前的字节
  与断点后的字节合成帧。
- `BSP_Jy61_Uart_ReadByte`只返回当前epoch字节；队列中旧epoch前缀由主循环丢弃并
  计`rx_stale_discarded`。丢弃旧字节和读取一个新字节的共享索引操作在短PRIMASK
  临界区内完成，逐项释放中断。即使后续字节已入环，也不会越过断点。
- 共享写者：USART3 ISR是`rx_head`、环项/标签和epoch的唯一运行期写者；主循环是
  `rx_tail`唯一运行期写者。初始化/Abort由主循环在USART3 IRQ禁用且保存PRIMASK的
  短临界区内复位。`s_initialized`、`s_error`和共享索引使用volatile，错误为单字读。
- 统计`rx_received/rx_overflow_drops/rx_restart_failures/uart_errors`由ISR在本身
  不可被主循环打断的上下文中递增；主循环的统计递增（恢复尝试/成功/失败、
  初始化失败、旧epoch丢弃）用保存/恢复PRIMASK的短临界区。`GetStats`在同一临界区
  复制整个结构并读取epoch，因此多字段快照一致。临界区不含HAL调用、阻塞、解析或
  浮点；HAL AbortReceive/Receive_IT/DeInit均在临界区外。
- `AttitudeService`自身状态和解析统计仅主循环写；它使用BSP的一致快照检测epoch。
  `GetSnapshot`若发现ISR已发布新epoch但尚未Poll，也立即返回`valid=false`。

### R2：ReadByte单次调用的严格工作量上界

- `BSP_JY61_UART_READ_MAX_STALE_DISCARDS = BSP_JY61_UART_RX_RING_SIZE - 1 = 127`。
- 每次`ReadByte`入口将局部`stale_discards`置0。每个旧epoch项推进tail并递增统计
  后也递增局部计数；恢复PRIMASK后立即检查预算。第127个旧项丢弃后直接返回
  `ERR_NOT_FOUND`，不再读取下一项。因此一次调用最多丢弃127个旧epoch字节；
  如果返回正常字节，则至多返回一个当前epoch字节，之前最多丢弃126个旧项。
- 预算耗尽时tail已保存，下一次调用从该位置继续；即使ISR在每次恢复中断的窗口
  继续入环和溢出，也不能延长本次调用。正常当前epoch字节顺序与原先FIFO一致。
- 每次旧项检查的临界区仍只含共享索引/统计的短操作，无HAL调用、解析或等待。

## STM32F1 HAL 1.1.10初始化失败复核（R1）

- `Drivers/STM32F1xx_HAL_Driver/Src/stm32f1xx_hal.c:58-65`：HAL版本1.1.10。
- 同目录`stm32f1xx_hal_uart.c:354-423`的`HAL_UART_Init`对非空句柄先运行（宏启用时回调）
  `HAL_UART_MspInit`，再置`gState=BUSY`、配置并使能外设，最后令`gState/RxState=READY`、
  `ErrorCode=NONE`并返回`HAL_OK`。源码中唯一`return HAL_ERROR`是`huart==NULL`；
  MSP返回void，不向`HAL_UART_Init`报告失败。本项目传`&huart3`，正常不会进入失败返回。
- `BSP_Jy61_Uart_Init`保留对HAL状态返回值的防御性检查（便于Fake注入/未来HAL变化），
  但没有为不存在的非空HAL_Init失败路径额外调用DeInit，也未更改现有清理顺序。
- 同文件`HAL_UART_DeInit`（672-709）禁用外设、调用MSP DeInit，令
  `gState/RxState=RESET`并解锁；后续`HAL_UART_Init`遇到RESET会重新执行MSP初始化。
  `UART_Start_Receive_IT`（3236-3257）由`HAL_UART_Receive_IT`调用，在合法初始化后设置接收状态并返回HAL_OK。
  若接收启动异常失败，现有BSP调用`HAL_UART_DeInit`后返回错误；HAL状态已回到RESET，
  时钟/GPIO已撤销，因此下次重试可完整重新初始化。上述为源码契约核验，主机Fake的失败注入
  仅验证软件分支，不是对真实HAL错误时序的硬件验证。

## USART3硬件错误分类统计（阶段4-D / R2时序修复）

- HAL 1.1.10在带RXNE的错误IRQ中先设置`huart3.ErrorCode`，再调用`UART_Receive_IT`
  触发RxCplt。原BSP在该RxCplt内重挂`HAL_UART_Receive_IT`，HAL的
  `UART_Start_Receive_IT`会清`ErrorCode=NONE`，之后HAL仍调用ErrorCallback，导致
  分类读取到0而总回调仍增长。这是R1实测“总/Uart/recoveries/rx_received相等、
  四分类全0”的源码级解释。
- R2在`BSP_Jy61_Uart_OnRxComplete`重挂前保存当时的`huart3.ErrorCode`到ISR专用
  快照；非零记有效，零则明确令快照无效，不能沿用旧位。`OnError`优先使用有效且
  非零的快照，否则回退到回调现场的`huart3.ErrorCode`；读取后立即清空快照，单次
  消费，无旧位污染。没有RxCplt的纯错误继续通过现场ErrorCode分类；异常零错误码
  仍只增加总回调、不分类。
- 快照仅由同一USART3 ISR嵌套链写入/消费，无新增嵌套；主循环只在USART3 IRQ禁用
  的Init/Abort临界区复位它。不读`SR/DR`、不改HAL ErrorCode或标志、不改变
  AbortReceive/清标志/Receive_IT恢复顺序。
- HAL 1.1.10位值：PE=0x1、NE=0x2、FE=0x4、ORE=0x8。`uart_errors`每次回调只加1；
  `fe_errors/ne_errors/ore_errors/pe_errors`对各自置位位分别加1，多位同时置位时
  分类增量之和可大于总增量。未知位只增加总回调数。
- 各计数均保持`uint32_t`自然模2^32回绕；分类字段独立。ISR直接更新自己的字段，主
  循环`GetStats`仍以保存PRIMASK的短临界区复制一致快照；AttitudeService只读转发新增
  分类和`recovery_attempts/recovery_failures/recoveries/rx_received/rx_restart_failures`。
- 临时诊断扩展为四条整帧：值、有效/校验/软件Overflow、`Errors FE/NE/ORE/PE`、
  `Recovery recoveries/recovery_failures/rx_received/rx_restart_failures`。每行最大
  长度126/89/69/119字节（含CRLF），各自不超过调试TX容量128。
- ORE硬件错误位与`Overflow`统计不同：后者是软件128项环满丢弃计数，硬件ORE经HAL
  进入UartErrors/ore_errors。真实错误位与物理原因仍需实机读取新诊断字段确认。
- 主机Fake HAL同步为真实顺序：先置ErrorCode，再在RXNE pending时执行RxCplt（BSP
  重挂清ErrorCode），之后才决定ORE/非阻塞路径并调用ErrorCallback；非阻塞路径在
  回调后清ErrorCode，阻塞ORE保留到恢复。测试覆盖RXNE+FE、NE、ORE、PE、多位组合、
  无RXNE的ORE回退、连续不同错误无快照残留及恢复计数。

## 运行期寄存器与原始错误现场（阶段4-E）

- 仅`JY61_DIAG_ENABLE=1`编译BSP的运行期诊断结构/getter/采集。`BSP_Jy61_Uart_Init`
  在HAL UART初始化及单字节Receive_IT成功后、使能NVIC前，一次性采集
  `HAL_RCC_GetPCLK1Freq()/huart3.Init字段/BRR/CR1/CR2/CR3/RCC->CR/CFGR/GPIOB->CRH`，
  以valid标记发布；重复Init不重采样，Init/Abort使旧valid失效并清原始计数。
- `BSP_Jy61_Uart_IrqHandler`在HAL调用前仅只读一次`USART3->SR`，按
  `USART_SR_NE/FE/ORE/PE`（硬件位值与HAL ErrorCode不同）累计raw_*并首次锁存
  SR/CR1/CR2/CR3/GPIOB_CRH/IDR；不读DR、不写寄存器、不做格式化或发送。随后原样
  调用HAL，R2快照/接收/恢复/解析语义未改。
- Getter在保存/恢复PRIMASK的短临界区复制固定结构；raw计数为uint32自然回绕。
  该原始证据与旧HAL ErrorCallback统计分开，便于验证配置/物理层问题是否先于恢复。
  主机Fake模拟SR置位、DR读清RXNE/错误位、宏清错与DR读计数、BRR生成；实机实际
  寄存器/波形仍需烧录后读取。
