# 独立1500µs中位实验构建（非生产）

## 定位与安全边界

该选项只用于受控台架准备，不是生产固件，不代表1500µs已通过实物安全验收。
生产`Config/servo_safety_config.h`、`Config/wing_config.h`保持原件及默认禁用值；
不要把它们改成实验数值，不要把实验产物当正式发布固件烧录或分发。

实验构建只把安全范围设为单点闭区间`[1500,1500]µs`，`WING_PRESET_CONFIGURED=0`。
它复用现有L/R/B命令验证固定中位：仅1500被接受，其他脉宽被拒绝；START仍被
Wing预设门拒绝，不创建Wing任务、不更新左右目标。输出会持续保持到STOP/S、
故障或断电，不会自动退出；没有蓝牙失联自动停止。必须在独立限流供电、卸载
翼面且有物理断电手段的台架上由授权人员验证，不能依赖此软件入口作为急停。

## 启用与隔离

根`CMakeLists.txt`新增默认OFF选项`SERVO_CENTER_LAB_BUILD`。仅在显式
`-DSERVO_CENTER_LAB_BUILD=ON`的独立目录中，对固件目标追加：

```text
SERVO_CENTER_LAB_BUILD=1U
SERVO_SAFETY_RANGE_ENABLED=1U
SERVO_SAFETY_MIN_PULSE_US=1500U
SERVO_SAFETY_MAX_PULSE_US=1500U
WING_PRESET_CONFIGURED=0U
```

并仅在该条件下编译`Application/servo_center_lab_guard.c`；其静态断言要求实际
生效值正是上述配置并保持TIM3名义333Hz配置。默认生产目标不定义这些覆盖宏、
不编译该护栏文件。不要把ON写进正式Debug/Release缓存或生产发布流程。

PowerShell示例（独立仓库外目录；若已有内容先人工确认，不能覆盖现有Debug/Release）：

```powershell
$repo = 'D:\Butterfly\Bioinspired-Butterfly'
foreach ($cfg in 'Debug','Release') {
    $dir = "D:\Butterfly\servo-center-lab\$cfg"
    cmake -S $repo -B $dir -G 'MinGW Makefiles' `
        "-DCMAKE_TOOLCHAIN_FILE=$repo\cmake\gcc-arm-none-eabi.cmake" `
        "-DCMAKE_BUILD_TYPE=$cfg" -DSERVO_CENTER_LAB_BUILD=ON
    if ($LASTEXITCODE -ne 0) { throw 'configure failed' }
    cmake --build $dir --parallel 1
    if ($LASTEXITCODE -ne 0) { throw 'build failed' }
}
```

产物位于各实验目录：`Bioinspired-Butterfly.elf/.hex/.bin/.map`。重新配置生产
必须使用未设置`SERVO_CENTER_LAB_BUILD=ON`的独立目录并检查实际预处理宏，不能
复用实验缓存。结果文件`effective-macros-*.txt`必须来自实际compile_commands
命令的预处理器输出，不以CMake选项文本单独作为证据。
