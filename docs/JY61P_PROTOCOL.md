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
  单字节、写环、重挂单字节HAL接收。错误时只关闭USART3中断，主循环恢复；不调用
  USART2的Abort/错误锁存，也不改变USART1发送。
- `Modules/jy61`：无HAL纯字节流解析，只接受校验和正确的0x51/0x52/0x53产出工程值。
- `Application/attitude_service`：单条应用快照。三组数据分别记录收帧时间，只有三组
  都在250ms设计时限内（包含边界）才`valid=true`；超时或通信错误时保留最后数值供
  诊断，但`valid=false, stale=true`。250ms/每轮32字节/重试1000ms是软件策略常量，
  不是厂商协议参数。

## 验证限制

全部测试向量由上述已确认的字段与公式构造，属于协议软件测试，不是从实际模块采集
的真实数据。尚未上电、测量逻辑电平/波特率、确认实物固件为默认配置或完成通信验证。
