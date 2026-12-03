# PC 端单元测试工程（使用主机 GCC，不依赖 STM32 HAL / 交叉工具链）。
# 与固件主工程相互独立，单独配置与构建。
cmake_minimum_required(VERSION 3.22)
project(butterfly_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

enable_testing()

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
    ${CMAKE_CURRENT_SOURCE_DIR}/../Application
    ${CMAKE_CURRENT_SOURCE_DIR}/../Modules/actuator
)

add_executable(test_error_code test_error_code.c ../Common/error_code.c)
add_test(NAME test_error_code COMMAND test_error_code)

add_executable(test_app_state test_app_state.c ../Application/app_state.c)
add_test(NAME test_app_state COMMAND test_app_state)

add_executable(test_actuator test_actuator.c ../Modules/actuator/actuator.c)
add_test(NAME test_actuator COMMAND test_actuator)

add_executable(test_common_time test_common_time.c ../Common/common_time.c)
add_test(NAME test_common_time COMMAND test_common_time)
