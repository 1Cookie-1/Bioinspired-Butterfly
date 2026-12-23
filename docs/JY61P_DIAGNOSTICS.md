# JY61P临时USART1诊断输出（阶段4-C～4-E）

## 启用与关闭

诊断默认关闭。`Config/jy61_diag_config.h`中`JY61_DIAG_ENABLE`默认0，
`JY61_DIAG_PERIOD_MS`默认200（显式启用时允许100..200ms）。默认固件不引用
`Jy61Diag_Poll`，BSP运行期寄存器采集、结构体和getter也由同一宏完全排除；链接器
删除诊断空实现，不输出、不加RAM/Flash。阶段4-E实测OFF大小与基线完全一致。

仅用于台架验证的固件显式开启根CMake选项：

```powershell
cmake -S . -B build/JY61-diag -G "MinGW Makefiles" `
  -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake `
  -DCMAKE_BUILD_TYPE=Debug -DJY61_DIAG_ENABLE=ON
cmake --build build/JY61-diag
```

`JY61_DIAG_ENABLE=ON`只向固件目标添加宏，不改UART/时钟/GPIO配置、JY61P协议、
恢复策略或舵机。所有诊断只经现有USART1调试口发送；USART3仍9600，USART1调试仍
115200，USART2独立。

## 调用关系

`App_Init`在姿态服务初始化后条件调用`Jy61Diag_Init`；`App_Loop`在
`AttitudeService_Poll`后条件调用`Jy61Diag_Poll(BSP_Time_GetMs())`。
`Jy61Diag_Poll`主循环只读调用`AttitudeService_GetSnapshot/GetStats`与
`BSP_Jy61_Uart_GetRuntimeDiag`。输出只用现有
`BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART1,...)`非阻塞整帧提交；诊断模块
不直接读写USART3、GPIO、RCC或解析器。BSP采集代码不输出、不格式化、不读DR。

## 周期性四条输出

每默认200ms最多采集一组。以下为值、状态、HAL分类、恢复/RX统计四条（示例数值
为构造场景，不是实物测量）：

```text
IMU Accel(g) X=+8.000 Y=-8.000 Z=+4.000 Gyro(dps) X=+250.00 Y=-250.00 Z=+125.00 Roll=+45.00 Pitch=-22.50 Yaw=+90.00
IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0
IMU Errors FE=0 NE=0 ORE=0 PE=0
IMU Recovery recoveries=0 recovery_failures=0 rx_received=33 rx_restart_failures=0
```

- Accel单位g/3位小数；Gyro为°/s、角度为°/2位小数。显示定点舍入不是新增测量
  精度。`Valid/Stale`来自姿态服务及250ms超时。
- `ChecksumErrors`来自解析器；`Overflow`是BSP软件128项环满丢弃；`UartErrors`
  是USART3 HAL ErrorCallback次数，不等于原始SR事件数。
- `Errors`的FE/NE/ORE/PE是HAL ErrorCode的HAL分类统计：R1曾因RxCplt重挂清
  ErrorCode而总增长、分类全0；R2在`OnRxComplete`重挂前保存快照、`OnError`优先
  消费有效非零快照并立即清空，零/无效回退现场ErrorCode。一次回调总+1、各置位类别
  分别+1；HAL `ErrorCode`位值与SR位编号不同，不能混用。
- `Recovery`来自BSP统计；`rx_received`是HAL RxCplt交付次数，包含带错误字节。
  各旧统计仍为uint32自然模2^32回绕，语义未改。错误字节先入环打旧epoch，
  OnError递增epoch；`AttitudeService`丢部分候选/清freshness，BSP `ReadByte`丢弃旧
  epoch，因此错误数据不进入解析器/姿态计算。

## 阶段4-E：运行期配置快照

`BSP_Jy61_Uart_Init`在USART3 HAL初始化且`HAL_UART_Receive_IT`成功之后、启用
NVIC之前，在非中断上下文一次性读取并保存：

```text
HAL_RCC_GetPCLK1Freq(), huart3.Init.BaudRate/WordLength/StopBits/Parity/Mode/
HwFlowCtl/OverSampling, USART3->BRR/CR1/CR2/CR3, RCC->CR/CFGR, GPIOB->CRH
```

结构体`BSP_Jy61_UartConfigSnapshot_t`有`valid`；只有成功初始化时发布，Init/Abort
清除有效位。幂等重复Init不重采；运行中不调用HAL_RCC函数。实际值通过首组有界
十六进制输出：

```text
IMU CFG PCLK1=36000000 BAUD=9600 WORD=00000000 STOP=00000000 PARITY=00000000 MODE=0000000C FLOW=00000000 OVER=00000000
IMU CFGREG BRR=00000EA6 CR1=0000200C CR2=00000000 CR3=00000000 RCCCR=03030083 RCCCFGR=0000001A CRH=444444B4
```

上面是主机Fake正常初始化场景的格式示例，不是实物寄存器实测。PCLK1/BAUD为十进制；
WORD/STOP/PARITY/MODE/FLOW/OVER及寄存器值为8位大写十六进制，字段为采集到的
`huart3.Init`值。配置只会成功输出一次；无效时不输出伪造零数据。真实是否
PCLK1=36MHz、BRR=0xEA6等仍需实机读取这些输出确认。

## 阶段4-E：首次原始错误现场

`BSP_Jy61_Uart_IrqHandler`只在`HAL_UART_IRQHandler(&huart3)`之前做以下固定工作：

1. 只读一次`USART3->SR`到局部变量，不写任何USART寄存器，不读DR。
2. 若`NE|FE|ORE|PE`任一置位，`raw_error_events++`并分别按位增加
   `raw_ne_events/raw_fe_events/raw_ore_events/raw_pe_events`。
3. 只在首个错误且`first_error.valid==false`时保存完整原始SR、CR1、CR2、CR3、
   GPIOB->CRH、GPIOB->IDR，最后置valid；之后不覆盖首次现场。
4. 随即原样调用`HAL_UART_IRQHandler(&huart3)`，不改变HAL的SR/DR清错顺序。

注意原始SR的NE/FE/ORE/PE位编号与HAL ErrorCode分类位不同；Fake按真实位值映射。
原始计数只代表USART3 IRQ入口看到SR错误的次数，不是HAL ErrorCallback次数，也不与
旧`ne_errors/...`混为同一字段。读SR本身不清标志；正常无错IRQ不增加raw计数。
`raw_error_events`及各分类与旧统计一样使用uint32模2^32回绕。

首次错误现场只输出一次（完成格式化并纳入待发集时标记），格式：

```text
IMU RAW FIRST SR=00000024 CR1=0000200C CR2=00000000 CR3=00000000 CRH=444444B4 IDR=0000FFFF
```

示例代表主机Fake注入RXNE+NE的SR值0x24；仅演示字段，不是实物结果。SR/CR/CRH/
IDR均为8位十六进制，IDR是低16位GPIO输入数据寄存器的只读采样。有效快照未出现前
不输出该行；输出后不会重播或覆盖。

## 原始错误累计低频输出

首个原始错误出现时先输出一次当前累计；之后仅当`raw_error_events!=0`且距上次原始
累计输出≥1000ms，才在新一组中增加一行。无原始错误不周期打印零值；1000ms为固定
本地诊断节奏，不受200ms基组节拍改变：

```text
IMU RAW ERR EVENTS=1 NE=1 FE=0 ORE=0 PE=0
```

events是入口SR命中至少一个错误位的IRQ次数；一次NE+FE同时置位events只+1、NE/FE
各+1。计数为完整uint32十进制。不输出HAL软件分类或恢复状态到此行。

## 缓冲区、并发与非阻塞

- BSP `s_runtime_diag`是静态固定结构；ISR只在USART3上下文中写，Init/Abort在
  NVIC禁用时清。主循环`BSP_Jy61_Uart_GetRuntimeDiag`沿用保存/恢复PRIMASK的短临界区
  复制整个结构，配置采样发布也用短PRIMASK；临界区内无格式化、发送、HAL RCC调用或
  长等待。GetRuntimeDiag与GetStats都是只读内存getter，不碰外设寄存器。
- 单字节RxCplt/OnError快照只由同一USART3中断调用链交接；原始SR采集在HAL前，不
  影响R2 ErrorCode快照、环head/tail、entry epoch、恢复调用或Attitude规则。
- 诊断待发静态区从4增至最多8条×128字节。每200ms基组仍4条；配置2条仅一次；
  首次现场1条仅一次；原始累计1条最多每1000ms。通常只有基组，原始错误活跃时
  额外低频一条，不是每组8条无限打印。
- 全部行含CRLF最大：值126、Valid/统计89、Errors69、Recovery119、CFG128、
  CFGREG109、RAW FIRST92、RAW ERR88字节，均≤USART1调试TX单帧容量128。缓存越界
  标记使该组不提交；仍逐条整帧TryWrite，仅当前条接受后才发下条。NO_SPACE保留
  完整待发集；未发完前不采新组，调试其他错误时放弃该组待发（不重播首次行）。
- 未新增USART3中断发送、格式化或阻塞；ISR只多一次SR读、位测试和固定赋值/递增。
  原始配置采样仅在初始化的非中断路径。USART1与USART2 BSP未改；USART1调试输出
  可能占用原best-effort镜像容量但不写USART2/3。诊断输出成功只表示本机USART1
  入队/发送完成，不证明PC收到，不证明物理层恢复正常。

## 主机验证与限制

- `test_bsp_jy61_uart_runtime_diag`225项（启用独立目标）：配置字段/一次性发布、
  正常RX不增raw、NE/FE/ORE/PE各自及NE+FE组合、events一次/位分别一次、首次现场
  不覆盖、getter不清SR不读DR、HAL入口前DR读取计数保持、原始与HAL旧统计独立、
  恢复计数语义不变。
- `test_jy61_diag`186项：四条基组、一次性CFG两行、首次RAW一次、1000ms累计低频、
  不重播配置/首次；R2组合RXNE+错误仍输出HAL分类/恢复；周期/队列压力继续。
- `test_jy61_diag_disabled`10项：关闭态USART1零输出且USART3仍挂接收；诊断OFF
  固件Flash/RAM与基线完全一致。`test_bsp_jy61_uart`1322项、`test_attitude_service`
  293项、`test_jy61_protocol`82项等旧回归继续，完整Debug/Release各56个CTest、
  273361项断言通过。Fake补USART3 SR/DR/BRR/CR、RCC/GPIO只读模拟和DR读计数；
  AbortReceive不清ErrorCode与真实HAL一致，Receive_IT成功才清。
- 仍未实物验证：真实CFG值/BRR是否与配置一致、原始SR是否真是NE/FE、PB11波形/
  接地/噪声根因、ISR实际延迟、USART1 PC显示与长时间回绕。采集此证据不等于修复
  故障；本阶段没有改恢复策略、波特率、GPIO、时钟、DMA、解析器、舵机或协议。
