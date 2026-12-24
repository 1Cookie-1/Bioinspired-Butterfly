# PC 端单元测试工程（使用主机 GCC，不依赖 STM32 HAL / 交叉工具链）。
# 与固件主工程相互独立，单独配置与构建。
cmake_minimum_required(VERSION 3.22)
project(butterfly_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(-Wall -Wextra -Werror)
endif()

if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug)
endif()

enable_testing()

include_directories(
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_SOURCE_DIR}/../Common
    ${CMAKE_CURRENT_SOURCE_DIR}/../Application
    ${CMAKE_CURRENT_SOURCE_DIR}/../Modules/actuator
    ${CMAKE_CURRENT_SOURCE_DIR}/../Modules/protocol
    ${CMAKE_CURRENT_SOURCE_DIR}/../Modules/response
    ${CMAKE_CURRENT_SOURCE_DIR}/../Modules/jy61
    ${CMAKE_CURRENT_SOURCE_DIR}/../Modules/servo
    ${CMAKE_CURRENT_SOURCE_DIR}/../Modules/servo_control
    ${CMAKE_CURRENT_SOURCE_DIR}/../Config
    ${CMAKE_CURRENT_SOURCE_DIR}/../BSP/bsp_board
    ${CMAKE_CURRENT_SOURCE_DIR}/../BSP/bsp_gpio
    ${CMAKE_CURRENT_SOURCE_DIR}/../BSP/bsp_pwm
    ${CMAKE_CURRENT_SOURCE_DIR}/../BSP/bsp_time
    ${CMAKE_CURRENT_SOURCE_DIR}/../BSP/bsp_uart
    ${CMAKE_CURRENT_SOURCE_DIR}/../BSP/bsp_jy61_uart
)

add_executable(test_error_code test_error_code.c ../Common/error_code.c)
add_test(NAME test_error_code COMMAND test_error_code)

add_executable(test_command_parser test_command_parser.c ../Modules/protocol/command_parser.c)
add_test(NAME test_command_parser COMMAND test_command_parser)

add_executable(test_app_state test_app_state.c)
foreach(scenario normal fault invalid queue matrix)
    add_test(NAME test_app_state_${scenario} COMMAND test_app_state ${scenario})
endforeach()

add_executable(test_actuator test_actuator.c ../Modules/actuator/actuator.c)
foreach(scenario normal missing init_failure enable_failure target_failure stop_failure fault)
    add_test(NAME test_actuator_${scenario} COMMAND test_actuator ${scenario})
endforeach()

add_executable(test_common_time test_common_time.c ../Common/common_time.c)
add_test(NAME test_common_time COMMAND test_common_time)

add_executable(test_app test_app.c
    ../Application/app.c ../Application/app_state.c)
add_test(NAME test_app_init_success COMMAND test_app success)
foreach(stage board pwm servo uart_init debug_init time gpio scheduler state_queue state_transition)
    add_test(NAME test_app_init_fail_${stage} COMMAND test_app ${stage})
endforeach()
add_test(NAME test_app_fault_stop COMMAND test_app fault)
add_test(NAME test_app_early_fault COMMAND test_app early_fault)
add_test(NAME test_app_uart_runtime COMMAND test_app uart_runtime)

add_executable(test_app_scheduler test_app_scheduler.c
    ../Application/app_scheduler.c ../Common/common_time.c)
add_test(NAME test_app_scheduler COMMAND test_app_scheduler)

add_executable(test_bsp_pwm test_bsp_pwm.c fakes/pwm_hal_fake.c ../BSP/bsp_pwm/bsp_pwm.c)
target_include_directories(test_bsp_pwm BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_bsp_pwm COMMAND test_bsp_pwm)

set(servo_control_test_sources
    fakes/pwm_hal_fake.c ../Modules/protocol/command_parser.c
    ../Modules/servo_control/servo_control.c ../Modules/servo/servo.c
    ../BSP/bsp_pwm/bsp_pwm.c)
add_executable(test_servo_control_disabled test_servo_control.c ${servo_control_test_sources})
target_include_directories(test_servo_control_disabled BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_servo_control_disabled COMMAND test_servo_control_disabled)

add_executable(test_servo_control_enabled test_servo_control.c ${servo_control_test_sources})
target_include_directories(test_servo_control_enabled BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_servo_control_enabled PRIVATE
    SERVO_SAFETY_RANGE_ENABLED=1U
    SERVO_SAFETY_MIN_PULSE_US=1200U
    SERVO_SAFETY_MAX_PULSE_US=1800U)
add_test(NAME test_servo_control_enabled COMMAND test_servo_control_enabled)

add_executable(test_servo_pending_stop test_servo_pending_stop.c ${servo_control_test_sources})
target_include_directories(test_servo_pending_stop BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_servo_pending_stop PRIVATE
    SERVO_SAFETY_RANGE_ENABLED=1U
    SERVO_SAFETY_MIN_PULSE_US=1200U
    SERVO_SAFETY_MAX_PULSE_US=1800U)
add_test(NAME test_servo_pending_stop COMMAND test_servo_pending_stop)

add_executable(test_servo_command_integration test_servo_command_integration.c
    fakes/uart_hal_fake.c fakes/pwm_hal_fake.c
    ../Application/app_link.c ../Application/wing_control.c ../Modules/protocol/command_parser.c
    ../Modules/response/response_resources.c
    ../Modules/servo_control/servo_control.c ../Modules/servo/servo.c
    ../BSP/bsp_pwm/bsp_pwm.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_servo_command_integration BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_servo_command_integration PRIVATE
    SERVO_SAFETY_RANGE_ENABLED=1U
    SERVO_SAFETY_MIN_PULSE_US=1200U
    SERVO_SAFETY_MAX_PULSE_US=1800U)
add_test(NAME test_servo_command_integration COMMAND test_servo_command_integration)

add_executable(test_servo_bench_mode test_servo_bench_mode.c ${servo_control_test_sources})
target_include_directories(test_servo_bench_mode BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_servo_bench_mode PRIVATE
    SERVO_BENCH_TEST_BUILD=1U
    SERVO_SAFETY_RANGE_ENABLED=1U
    SERVO_SAFETY_MIN_PULSE_US=1300U
    SERVO_SAFETY_MAX_PULSE_US=1700U
    WING_PRESET_CONFIGURED=0U)
add_test(NAME test_servo_bench_mode COMMAND test_servo_bench_mode)

add_executable(test_wing_control_production test_wing_control.c ../Application/wing_control.c)
target_include_directories(test_wing_control_production BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_wing_control_production COMMAND test_wing_control_production)

set(wing_control_test_sources test_wing_control.c fakes/pwm_hal_fake.c
    ../Application/wing_control.c ../Modules/servo_control/servo_control.c
    ../Modules/servo/servo.c ../BSP/bsp_pwm/bsp_pwm.c)
set(wing_control_test_definitions
    WING_PRESET_CONFIGURED=1U WING_PRESET_PERIOD_MS=400U WING_PRESET_UPDATE_MS=20U
    WING_PRESET_RIGHT_PHASE_MS=150U
    WING_PRESET_LEFT_MIN_US=1320U WING_PRESET_LEFT_MAX_US=1480U
    WING_PRESET_RIGHT_MIN_US=1340U WING_PRESET_RIGHT_MAX_US=1460U)
add_executable(test_wing_control_safety_disabled ${wing_control_test_sources})
target_include_directories(test_wing_control_safety_disabled BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_wing_control_safety_disabled PRIVATE ${wing_control_test_definitions})
add_test(NAME test_wing_control_safety_disabled COMMAND test_wing_control_safety_disabled)

add_executable(test_wing_control_enabled ${wing_control_test_sources})
target_include_directories(test_wing_control_enabled BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_wing_control_enabled PRIVATE ${wing_control_test_definitions}
    SERVO_SAFETY_RANGE_ENABLED=1U SERVO_SAFETY_MIN_PULSE_US=1200U
    SERVO_SAFETY_MAX_PULSE_US=1800U)
add_test(NAME test_wing_control_enabled COMMAND test_wing_control_enabled)

add_executable(test_wing_command_integration test_wing_command_integration.c
    fakes/uart_hal_fake.c fakes/pwm_hal_fake.c
    ../Application/app_link.c ../Application/wing_control.c
    ../Modules/protocol/command_parser.c ../Modules/response/response_resources.c
    ../Modules/servo_control/servo_control.c ../Modules/servo/servo.c
    ../BSP/bsp_pwm/bsp_pwm.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_wing_command_integration BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_wing_command_integration PRIVATE ${wing_control_test_definitions}
    SERVO_SAFETY_RANGE_ENABLED=1U SERVO_SAFETY_MIN_PULSE_US=1200U
    SERVO_SAFETY_MAX_PULSE_US=1800U)
add_test(NAME test_wing_command_integration COMMAND test_wing_command_integration)

add_executable(test_wing_partial_target_failure test_wing_partial_target_failure.c
    fakes/pwm_hal_fake.c ../Application/wing_control.c
    ../Modules/servo_control/servo_control.c ../Modules/servo/servo.c
    ../BSP/bsp_pwm/bsp_pwm.c)
target_include_directories(test_wing_partial_target_failure BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_wing_partial_target_failure PRIVATE
    WING_PRESET_CONFIGURED=1U WING_PRESET_PERIOD_MS=400U WING_PRESET_UPDATE_MS=20U
    WING_PRESET_RIGHT_PHASE_MS=150U
    WING_PRESET_LEFT_MIN_US=1320U WING_PRESET_LEFT_MAX_US=1480U
    WING_PRESET_RIGHT_MIN_US=1900U WING_PRESET_RIGHT_MAX_US=1960U
    SERVO_SAFETY_RANGE_ENABLED=1U SERVO_SAFETY_MIN_PULSE_US=1200U
    SERVO_SAFETY_MAX_PULSE_US=1800U)
add_test(NAME test_wing_partial_target_failure COMMAND test_wing_partial_target_failure)

add_executable(test_servo test_servo.c
    fakes/pwm_hal_fake.c ../Modules/servo/servo.c ../BSP/bsp_pwm/bsp_pwm.c)
target_include_directories(test_servo BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_servo COMMAND test_servo)

add_executable(test_bsp_uart test_bsp_uart.c
    fakes/uart_hal_fake.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_bsp_uart BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_bsp_uart COMMAND test_bsp_uart)

add_executable(test_app_link test_app_link.c
    fakes/uart_hal_fake.c ../Application/app_link.c ../Application/wing_control.c ../Modules/protocol/command_parser.c
    ../Modules/response/response_resources.c
    ../Modules/servo_control/servo_control.c ../Modules/servo/servo.c
    fakes/pwm_hal_fake.c ../BSP/bsp_pwm/bsp_pwm.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_app_link BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_app_link COMMAND test_app_link)

add_executable(test_uart_debug test_uart_debug.c
    fakes/uart_hal_fake.c ../Application/app_link.c ../Application/wing_control.c ../Modules/protocol/command_parser.c
    ../Modules/response/response_resources.c
    ../Modules/servo_control/servo_control.c ../Modules/servo/servo.c
    fakes/pwm_hal_fake.c ../BSP/bsp_pwm/bsp_pwm.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_uart_debug BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_uart_debug COMMAND test_uart_debug)

add_executable(test_uart_echo test_uart_echo.c
    fakes/uart_hal_fake.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_uart_echo BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_uart_echo COMMAND test_uart_echo)

add_executable(test_bsp_uart_frame test_bsp_uart_frame.c
    fakes/uart_hal_fake.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_bsp_uart_frame BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_bsp_uart_frame COMMAND test_bsp_uart_frame)

add_executable(test_bsp_uart_frame_wrap test_bsp_uart_frame.c
    fakes/uart_hal_fake.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_bsp_uart_frame_wrap BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_bsp_uart_frame_wrap PRIVATE
    BSP_UART_TX_INITIAL_COMPLETED=0xFFFFFFF0U)
add_test(NAME test_bsp_uart_frame_wrap COMMAND test_bsp_uart_frame_wrap wrap)

add_executable(test_response_resources test_response_resources.c
    ../Modules/response/response_resources.c)
add_test(NAME test_response_resources COMMAND test_response_resources)

add_executable(test_app_protocol test_app_protocol.c
    fakes/uart_hal_fake.c ../Application/app_link.c ../Application/wing_control.c ../Modules/protocol/command_parser.c
    ../Modules/response/response_resources.c
    ../Modules/servo_control/servo_control.c ../Modules/servo/servo.c
    fakes/pwm_hal_fake.c ../BSP/bsp_pwm/bsp_pwm.c ../BSP/bsp_uart/bsp_uart.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c)
target_include_directories(test_app_protocol BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_app_protocol COMMAND test_app_protocol)

add_executable(test_common_and_app test_common_and_app.c
    ../Application/app.c ../Application/app_state.c ../Application/app_scheduler.c ../Application/wing_control.c
    ../Common/common_time.c ../Modules/actuator/actuator.c)
foreach(scenario normal queue_fault external_fault actuator_fault uart_fault)
    add_test(NAME test_common_and_app_${scenario} COMMAND test_common_and_app ${scenario})
endforeach()

add_executable(test_jy61_protocol test_jy61_protocol.c ../Modules/jy61/jy61_protocol.c)
add_test(NAME test_jy61_protocol COMMAND test_jy61_protocol)

add_executable(test_bsp_jy61_uart test_bsp_jy61_uart.c
    fakes/uart_hal_fake.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c ../BSP/bsp_uart/bsp_uart.c)
target_include_directories(test_bsp_jy61_uart BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_bsp_jy61_uart COMMAND test_bsp_jy61_uart)

add_executable(test_attitude_service test_attitude_service.c
    fakes/uart_hal_fake.c ../Application/attitude_service.c
    ../Modules/jy61/jy61_protocol.c ../Common/common_time.c
    ../BSP/bsp_jy61_uart/bsp_jy61_uart.c ../BSP/bsp_uart/bsp_uart.c)
target_include_directories(test_attitude_service BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
add_test(NAME test_attitude_service COMMAND test_attitude_service)

set(jy61_diag_test_sources
    fakes/uart_hal_fake.c ../Application/jy61_diag.c
    ../Application/attitude_service.c ../Modules/jy61/jy61_protocol.c
    ../Common/common_time.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c
    ../BSP/bsp_uart/bsp_uart.c)

add_executable(test_jy61_diag test_jy61_diag.c ${jy61_diag_test_sources})
target_include_directories(test_jy61_diag BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_jy61_diag PRIVATE JY61_DIAG_ENABLE=1U)
add_test(NAME test_jy61_diag COMMAND test_jy61_diag)

add_executable(test_jy61_diag_disabled test_jy61_diag.c ${jy61_diag_test_sources})
target_include_directories(test_jy61_diag_disabled BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_jy61_diag_disabled PRIVATE JY61_DIAG_ENABLE=0U)
add_test(NAME test_jy61_diag_disabled COMMAND test_jy61_diag_disabled)

add_executable(test_jy61_diag_boundaries test_jy61_diag_boundaries.c
    fakes/uart_hal_fake.c ../Application/jy61_diag.c ../Common/common_time.c
    ../BSP/bsp_jy61_uart/bsp_jy61_uart.c ../BSP/bsp_uart/bsp_uart.c)
target_include_directories(test_jy61_diag_boundaries BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_jy61_diag_boundaries PRIVATE JY61_DIAG_ENABLE=1U)
add_test(NAME test_jy61_diag_boundaries COMMAND test_jy61_diag_boundaries)

add_executable(test_bsp_jy61_uart_runtime_diag test_bsp_jy61_uart_runtime_diag.c
    fakes/uart_hal_fake.c ../BSP/bsp_jy61_uart/bsp_jy61_uart.c ../BSP/bsp_uart/bsp_uart.c)
target_include_directories(test_bsp_jy61_uart_runtime_diag BEFORE PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/fakes)
target_compile_definitions(test_bsp_jy61_uart_runtime_diag PRIVATE JY61_DIAG_ENABLE=1U)
add_test(NAME test_bsp_jy61_uart_runtime_diag COMMAND test_bsp_jy61_uart_runtime_diag)
