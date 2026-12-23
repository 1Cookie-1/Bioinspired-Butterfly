# JY61P临时USART1诊断输出（阶段4-C，阶段4-D硬件错误分类）

## 启用方式

诊断默认关闭。`Config/jy61_diag_config.h`中`JY61_DIAG_ENABLE`默认0，
`JY61_DIAG_PERIOD_MS`默认200（允许显式配置100..200ms）。默认固件不引用
`Jy61Diag_Poll`，链接器删除空实现，不产生额外USART1输出。

仅用于台架验证的固件可显式开启根CMake选项：

```powershell
cmake -S . -B build/JY61-diag -G "MinGW Makefiles" `
  -DCMAKE_TOOLCHAIN_FILE=cmake/gcc-arm-none-eabi.cmake `
  -DCMAKE_BUILD_TYPE=Debug -DJY61_DIAG_ENABLE=ON
cmake --build build/JY61-diag
```

`JY61_DIAG_ENABLE=ON`只向固件目标添加宏，不改UART配置、JY61P协议或舵机。

## 调用关系和输出

`App_Init`在姿态服务初始化后条件调用`Jy61Diag_Init`；`App_Loop`在
`AttitudeService_Poll`后条件调用`Jy61Diag_Poll(BSP_Time_GetMs())`。
诊断模块只调用`AttitudeService_GetSnapshot(now,&snapshot)`与
`AttitudeService_GetStats(&stats)`读取数据，不直接读USART3、不调用解析器或驱动。
输出只调用现有`BSP_Uart_TryWriteFrame(BSP_UART_INSTANCE_USART1,...)`，不操作USART2。

每200ms默认最多采集一组，输出四条独立整帧ASCII行（`\r\n`结束）：

```text
IMU Accel(g) X=+8.000 Y=-8.000 Z=+4.000 Gyro(dps) X=+250.00 Y=-250.00 Z=+125.00 Roll=+45.00 Pitch=-22.50 Yaw=+90.00
IMU Valid=1 Stale=0 ChecksumErrors=0 UartErrors=0 Overflow=0
IMU Errors FE=0 NE=0 ORE=0 PE=0
IMU Recovery recoveries=0 recovery_failures=0 rx_received=33 rx_restart_failures=0
```

- Accel单位g，显示3位小数；Gyro单位°/s、角度单位°，显示2位小数。显示值由姿态
  `float`四舍五入到十进制定点，用于人工诊断，不是新的测量/校准精度。
- `Valid`来自三组数据均在250ms内的综合有效标志；`Stale`来自姿态服务的
  invalid-but-seen标志。过期时原数值仍可显示，但`Valid=0 Stale=1`。
- 后三项分别取`AttitudeServiceStats_t`的`checksum_errors`、`uart_errors`、
  `rx_overflow_drops`；计数为完整uint32十进制。
- `Errors`的FE/NE/ORE/PE分别来自USART3 HAL错误回调进入BSP时读取的
  `huart3.ErrorCode`位；一次回调总`UartErrors`只加1，每个置位类别分别加1，多个位
  同时置位可令各分类增量之和大于总增量。分类不读取DR、不改变HAL标志或恢复流程。
- `Recovery`的recoveries/recovery_failures/rx_received/rx_restart_failures来自BSP
  统计；总UartErrors、分类和恢复计数均为uint32自然模2^32回绕。显示诊断不改变
  统计策略。
- 正常采样值行约117字节含CRLF，最宽负满量程126字节；统计行最宽（三个uint32均
  为4294967295）89字节；Errors行最宽69字节；Recovery行最宽119字节。四条各自
  不超过现有128字节调试TX容量，构建时仍有边界检查。每次只提交一个完整整帧，
  不会在TX队列中形成半行。

## 非阻塞和有界性

- 一次`Jy61Diag_Poll`最多读取一次姿态快照/统计、格式化四条固定上界行、尝试提交
  一个整帧。没有等待TXE/TC、延时、动态分配或HAL阻塞调用。
- 四条按值、状态/校验与软件环溢出、硬件错误分类、接收/恢复计数的顺序提交；
  前一条被接受后才由后续主循环调用重试下一条`TryWriteFrame`，直至完整接受或
  调试通道报错放弃。NO_SPACE时保留整行，不写半帧、不连续忙等；未完成四条待发集
  时不采集下一组，避免无界排队。每次调用仍只尝试提交一帧。
- 现有USART1整帧提交内部沿用短PRIMASK保护索引；新模块不在ISR运行，也不改变
  USART1/USART2 BSP。诊断行可能占用调试TX容量，使同时进行的App_Link原始RX镜像
  发生既有best-effort dropped；不会丢USART2接收字节或终止USART2，也不会影响
  USART3接收。调试输出成功只表示本机USART1入队/发送完成，不证明PC接收。

## 主机验证

`test_jy61_diag`启用诊断并使用真实主机AttitudeService、JY解析器和UART Fake，核对
有效三轴值、仅收到部分帧的invalid、250ms超时stale但保留数值、校验/UART/溢出
错误统计、硬件错误分类文本、recoveries/recovery_failures/rx_received输出、
100..200ms周期限流及毫秒回绕、首次发射、调试队列压力下无半帧且延后完成。
`test_jy61_diag_disabled`默认关闭配置下建立有效姿态并反复Poll，断言USART1
无启动/无输出、USART2无回调/NVIC影响、USART3仍处于已挂接收状态。
`test_jy61_diag_boundaries`以最大负满量程和全部uint32统计为4294967295校验四条
整帧长度/内容与原子提交。`test_bsp_jy61_uart`的纯分类辅助函数测试覆盖FE、NE、
ORE、PE单独置位、多位同时置位、未知位只计总回调、字段独立模回绕和NULL安全。

这些是主机测试和固件构建检查；没有烧录或验证真实USART1波形、PC终端显示、JY61P
实物数据、中断延迟或电气电平。

R2时序修复后，`test_jy61_diag`的组合错误用例还同时注入RXNE pending与四个错误位，
在Fake按真实HAL先RxCplt后ErrorCallback的顺序下验证分类文本仍为FE=1 NE=2 ORE=1
PE=1、rx_received=1及恢复失败/成功计数；BSP测试用独立统计快照验证清零后不会污染
下一事件。
