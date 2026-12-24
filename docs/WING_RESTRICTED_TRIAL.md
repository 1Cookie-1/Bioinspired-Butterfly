# 正式第一版受限试运行配置入口（默认关闭）

## 当前状态与定位

正式`Config/servo_safety_config.h`与`Config/wing_config.h`完全未改，默认生产固件
仍为安全门关闭、WING_PRESET_CONFIGURED=0，START被拒绝，不会拍翼。
本入口只提供可复现的、默认关闭的人工受限试运行构建；**仓库当前没有可供直接
烧录的已使能试运行固件**，因为尚未提供下列经过确认的真实数值。它不替代、
不改变SERVO_CENTER_LAB_BUILD的1500µs单点中位实验构建，二者互斥，仍禁止把
固定中位保持称为扑翼。

## 独立输入（无任何数值默认值）

CMake缓存变量默认空；缺任一项或含非十进制数字，配置立即失败且不生成固件：

| 输入变量 | 映射 | 单位/含义 | 必须来自 |
| --- | --- | --- | --- |
| `WING_TRIAL_SAFETY_MIN_US` | `SERVO_SAFETY_MIN_PULSE_US` | µs，左右共用的已验证安全下限 | 真实机构+限流实测 |
| `WING_TRIAL_SAFETY_MAX_US` | `SERVO_SAFETY_MAX_PULSE_US` | µs，左右共用的已验证安全上限 | 同上 |
| `WING_TRIAL_PERIOD_MS` | `WING_PRESET_PERIOD_MS` | ms，固定一拍总周期 | 机构动态/整机确认 |
| `WING_TRIAL_RIGHT_PHASE_MS` | `WING_PRESET_RIGHT_PHASE_MS` | ms，右路相对相位偏移 | 左右机构/波形确认 |
| `WING_TRIAL_LEFT_MIN_US` | `WING_PRESET_LEFT_MIN_US` | µs，左翼三角波下端 | 左机构安全行程实测 |
| `WING_TRIAL_LEFT_MAX_US` | `WING_PRESET_LEFT_MAX_US` | µs，左翼三角波上端 | 同上 |
| `WING_TRIAL_RIGHT_MIN_US` | `WING_PRESET_RIGHT_MIN_US` | µs，右翼三角波下端 | 右机构安全行程实测 |
| `WING_TRIAL_RIGHT_MAX_US` | `WING_PRESET_RIGHT_MAX_US` | µs，右翼三角波上端 | 同上 |

`WING_RESTRICTED_TRIAL_BUILD=ON`仅隐式打开安全门/预设门并固定更新间隔为20ms；
更新20ms是第一版软件设计，不是安全行程实测。它不填任何端点/周期/相位：
这八个值必须由获得授权的人工从真实台架证据提供。500–2500µs商品宣传值、1500µs
图片中位、主机测试合成值都不能直接充当这些输入。若无法取得可靠值，保持拒绝，
不要使用本选项生成或烧录镜像。

## 隔离与编译期护栏

仅在**独立试运行构建目录**中显式：

```powershell
cmake -S D:\Butterfly\Bioinspired-Butterfly `
  -B D:\Butterfly\wing-restricted-trial\Debug `
  -G 'MinGW Makefiles' `
  -DCMAKE_TOOLCHAIN_FILE=D:\Butterfly\Bioinspired-Butterfly\cmake\gcc-arm-none-eabi.cmake `
  -DCMAKE_BUILD_TYPE=Debug `
  -DWING_RESTRICTED_TRIAL_BUILD=ON `
  -DWING_TRIAL_SAFETY_MIN_US=<已确认值> `
  -DWING_TRIAL_SAFETY_MAX_US=<已确认值> `
  -DWING_TRIAL_PERIOD_MS=<已确认值> `
  -DWING_TRIAL_RIGHT_PHASE_MS=<已确认值> `
  -DWING_TRIAL_LEFT_MIN_US=<已确认值> `
  -DWING_TRIAL_LEFT_MAX_US=<已确认值> `
  -DWING_TRIAL_RIGHT_MIN_US=<已确认值> `
  -DWING_TRIAL_RIGHT_MAX_US=<已确认值>
cmake --build D:\Butterfly\wing-restricted-trial\Debug --parallel 1
```

尖括号占位符不是数值示例；未替换为可靠实测值时配置会拒绝。不要复用默认
Debug/Release或SERVO_CENTER_LAB_BUILD缓存，也不要提交相应构建缓存。

启用时仅主固件目标得到：

```text
SERVO_SAFETY_RANGE_ENABLED=1
SERVO_SAFETY_MIN/MAX_PULSE_US=人工提供
WING_PRESET_CONFIGURED=1
WING_PRESET_PERIOD_MS/RIGHT_PHASE_MS=人工提供
WING_PRESET_LEFT/RIGHT_MIN/MAX_US=人工提供
WING_PRESET_UPDATE_MS=20
```

并仅在该模式编译`Application/wing_trial_guard.c`：静态断言安全窗是有效的
timer范围、四个拍翼端点全部位于共用安全闭区间内、预设已配置且更新间隔固定
20ms、TIM3名义333Hz参数保持，且不能与SERVO_CENTER_LAB_BUILD共存。基础
Wing/ServoControl静态断言及运行时安全门仍继续生效。

启用试运行后复用既有START/STOP/S/P与L/R/B协议：START非阻塞启动并经
PENDING→STARTED；STOP/S先取消Wing再停两路；P仍PONG。安全窗生效也意味着原有
L/R/B接受窗内目标，无法禁止合法旧命令，操作者必须遵守台架规程。

## 试运行风险（不能由编译消除）

已有软件只提供开环固定预设：启用后会持续拍翼直到STOP/S、检测到故障或掉电。
**蓝牙断连静默没有自动停止；若STOP未送达会继续动作。** 初始目标直接进入预设
相位，无自动软启动/回中过渡；左右目标逐个写，可能在自然更新边界发生一帧偏斜；
无位置/电流/堵转反馈。安全门只保证目标值在已配置区间内，不能验证该区间真实
机械安全、333Hz兼容、供电能力或硬件已断电。必须先限流、卸载、示波器与独立
急停台架验收，再授权装翼。
