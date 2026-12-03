# Bioinspired-Butterfly 电控工程

面向 STM32F103C8T6 的裸机 C11 电控固件。当前阶段建立软件骨架和 PC 端基础测试，不包含未经硬件资料确认的电机、舵机、传感器、遥控器或控制算法实现。主构建使用 CMake、Ninja 和 ARM GNU Toolchain，不使用 Keil。

详细架构、模块状态、待核实硬件事项和构建步骤见 [`docs/ARCHITECTURE.md`](docs/ARCHITECTURE.md)、[`docs/MODULES.md`](docs/MODULES.md)、[`docs/HARDWARE_TODO.md`](docs/HARDWARE_TODO.md)、[`docs/BUILD_GUIDE.md`](docs/BUILD_GUIDE.md)。

当前 PC 端测试：

```powershell
cmake -S tests -B build/pc-tests -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/pc-tests
ctest --test-dir build/pc-tests --output-on-failure
```

主控固件使用 `cmake --preset Debug` 与 `cmake --build --preset Debug` 构建。烧录前必须先核实板上 HSE 晶振、供电和外设引脚；当前构建成功不等于已完成硬件验证。
