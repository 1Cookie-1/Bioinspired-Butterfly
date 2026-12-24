cmake_minimum_required(VERSION 3.22)

#
# This file is generated only once,
# and is not re-generated if converter is called multiple times.
#
# User is free to modify the file as much as necessary
#

# Setup compiler settings
set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)


# Define the build type
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE "Debug")
endif()

# Set the project name
set(CMAKE_PROJECT_NAME Bioinspired-Butterfly)

# Enable compile command to ease indexing with e.g. clangd
set(CMAKE_EXPORT_COMPILE_COMMANDS TRUE)

# Core project settings
project(${CMAKE_PROJECT_NAME})
message("Build type: " ${CMAKE_BUILD_TYPE})

# Temporary JY61P USART1 diagnostics are opt-in for bring-up/test builds only.
option(JY61_DIAG_ENABLE "Enable temporary JY61P diagnostics on USART1" OFF)

# Non-production bench-only 1500 us midpoint build. Default OFF; this option
# must never be enabled in a formal Debug/Release production artifact.
# The production headers remain unchanged; these definitions apply only to the
# firmware target in an explicitly separate CMake build directory.
option(SERVO_CENTER_LAB_BUILD "Build isolated bench-only servo center firmware (never production)" OFF)

# Restricted first-version trial. Inputs deliberately have NO numeric defaults:
# only measured/approved values supplied on an explicit trial build may enable
# it. This is separate from the untouched production defaults and lab build.
option(WING_RESTRICTED_TRIAL_BUILD "Build an explicitly restricted wing trial (requires validated inputs)" OFF)
set(WING_TRIAL_SAFETY_MIN_US "" CACHE STRING "Validated common servo safety minimum in microseconds")
set(WING_TRIAL_SAFETY_MAX_US "" CACHE STRING "Validated common servo safety maximum in microseconds")
set(WING_TRIAL_PERIOD_MS "" CACHE STRING "Validated fixed wing cycle period in milliseconds")
set(WING_TRIAL_RIGHT_PHASE_MS "" CACHE STRING "Validated right-wing phase offset in milliseconds")
set(WING_TRIAL_LEFT_MIN_US "" CACHE STRING "Validated left-wing lower endpoint in microseconds")
set(WING_TRIAL_LEFT_MAX_US "" CACHE STRING "Validated left-wing upper endpoint in microseconds")
set(WING_TRIAL_RIGHT_MIN_US "" CACHE STRING "Validated right-wing lower endpoint in microseconds")
set(WING_TRIAL_RIGHT_MAX_US "" CACHE STRING "Validated right-wing upper endpoint in microseconds")

# Independent bench-only L/R/B test build. Default OFF; no guessed range.
# WING_PRESET_CONFIGURED remains 0, so this mode never creates a Wing task.
option(SERVO_BENCH_TEST_BUILD "Build isolated dual-servo bench-test firmware (requires validated common range)" OFF)
set(SERVO_BENCH_SAFETY_MIN_US "" CACHE STRING "Validated common bench-test safety minimum in microseconds")
set(SERVO_BENCH_SAFETY_MAX_US "" CACHE STRING "Validated common bench-test safety maximum in microseconds")

# Enable CMake support for ASM and C languages
enable_language(C ASM)

# Create an executable object type
add_executable(${CMAKE_PROJECT_NAME})

# Add STM32CubeMX generated sources
add_subdirectory(cmake/stm32cubemx)

# Link directories setup
target_link_directories(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined library search paths
)

# Add sources to executable
target_sources(${CMAKE_PROJECT_NAME} PRIVATE
    Application/app.c
    Application/app_entry.c
    Application/app_link.c
    Application/app_scheduler.c
    Application/app_state.c
    Application/attitude_service.c
    Application/jy61_diag.c
    Application/wing_control.c
    BSP/bsp_board/bsp_board.c
    BSP/bsp_gpio/bsp_gpio.c
    BSP/bsp_pwm/bsp_pwm.c
    BSP/bsp_jy61_uart/bsp_jy61_uart.c
    BSP/bsp_time/bsp_time.c
    BSP/bsp_uart/bsp_uart.c
    Common/common_time.c
    Common/error_code.c
    Modules/actuator/actuator.c
    Modules/jy61/jy61_protocol.c
    Modules/protocol/command_parser.c
    Modules/response/response_resources.c
    Modules/servo/servo.c
    Modules/servo_control/servo_control.c
)

# Add include paths
target_include_directories(${CMAKE_PROJECT_NAME} PRIVATE
    Application
    BSP/bsp_board
    BSP/bsp_gpio
    BSP/bsp_pwm
    BSP/bsp_jy61_uart
    BSP/bsp_time
    BSP/bsp_uart
    Common
    Config
    Modules/actuator
    Modules/jy61
    Modules/protocol
    Modules/response
    Modules/servo
    Modules/servo_control
)

# Add project symbols (macros)
target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
    # Add user defined symbols
)

if(JY61_DIAG_ENABLE)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE JY61_DIAG_ENABLE=1U)
endif()

if(SERVO_CENTER_LAB_BUILD AND WING_RESTRICTED_TRIAL_BUILD)
    message(FATAL_ERROR "SERVO_CENTER_LAB_BUILD and WING_RESTRICTED_TRIAL_BUILD are mutually exclusive.")
endif()

if(SERVO_BENCH_TEST_BUILD AND (SERVO_CENTER_LAB_BUILD OR WING_RESTRICTED_TRIAL_BUILD))
    message(FATAL_ERROR "SERVO_BENCH_TEST_BUILD cannot be combined with SERVO_CENTER_LAB_BUILD or WING_RESTRICTED_TRIAL_BUILD.")
endif()

if(SERVO_CENTER_LAB_BUILD)
    message(WARNING "SERVO_CENTER_LAB_BUILD=ON: bench-only [1500,1500] us firmware; not for production.")
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE Application/servo_center_lab_guard.c)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        SERVO_CENTER_LAB_BUILD=1U
        SERVO_SAFETY_RANGE_ENABLED=1U
        SERVO_SAFETY_MIN_PULSE_US=1500U
        SERVO_SAFETY_MAX_PULSE_US=1500U
        WING_PRESET_CONFIGURED=0U
    )
endif()

if(WING_RESTRICTED_TRIAL_BUILD)
    set(WING_TRIAL_INPUTS
        WING_TRIAL_SAFETY_MIN_US
        WING_TRIAL_SAFETY_MAX_US
        WING_TRIAL_PERIOD_MS
        WING_TRIAL_RIGHT_PHASE_MS
        WING_TRIAL_LEFT_MIN_US
        WING_TRIAL_LEFT_MAX_US
        WING_TRIAL_RIGHT_MIN_US
        WING_TRIAL_RIGHT_MAX_US
    )
    set(WING_TRIAL_MISSING "")
    foreach(WING_TRIAL_INPUT IN LISTS WING_TRIAL_INPUTS)
        if("${${WING_TRIAL_INPUT}}" STREQUAL "")
            list(APPEND WING_TRIAL_MISSING ${WING_TRIAL_INPUT})
        elseif(NOT "${${WING_TRIAL_INPUT}}" MATCHES "^[0-9]+$")
            message(FATAL_ERROR "${WING_TRIAL_INPUT} must be a plain non-negative decimal integer; no firmware generated.")
        endif()
    endforeach()
    if(NOT WING_TRIAL_MISSING STREQUAL "")
        message(FATAL_ERROR "Restricted wing trial requires validated inputs; missing: ${WING_TRIAL_MISSING}. No firmware generated.")
    endif()

    message(WARNING "WING_RESTRICTED_TRIAL_BUILD=ON: experimental wing firmware using explicitly supplied trial inputs.")
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE Application/wing_trial_guard.c)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        WING_RESTRICTED_TRIAL_BUILD=1U
        SERVO_SAFETY_RANGE_ENABLED=1U
        SERVO_SAFETY_MIN_PULSE_US=${WING_TRIAL_SAFETY_MIN_US}U
        SERVO_SAFETY_MAX_PULSE_US=${WING_TRIAL_SAFETY_MAX_US}U
        WING_PRESET_CONFIGURED=1U
        WING_PRESET_PERIOD_MS=${WING_TRIAL_PERIOD_MS}U
        WING_PRESET_UPDATE_MS=20U
        WING_PRESET_RIGHT_PHASE_MS=${WING_TRIAL_RIGHT_PHASE_MS}U
        WING_PRESET_LEFT_MIN_US=${WING_TRIAL_LEFT_MIN_US}U
        WING_PRESET_LEFT_MAX_US=${WING_TRIAL_LEFT_MAX_US}U
        WING_PRESET_RIGHT_MIN_US=${WING_TRIAL_RIGHT_MIN_US}U
        WING_PRESET_RIGHT_MAX_US=${WING_TRIAL_RIGHT_MAX_US}U
    )
endif()

if(SERVO_BENCH_TEST_BUILD)
    set(SERVO_BENCH_INPUTS
        SERVO_BENCH_SAFETY_MIN_US
        SERVO_BENCH_SAFETY_MAX_US
    )
    set(SERVO_BENCH_MISSING "")
    foreach(SERVO_BENCH_INPUT IN LISTS SERVO_BENCH_INPUTS)
        if("${${SERVO_BENCH_INPUT}}" STREQUAL "")
            list(APPEND SERVO_BENCH_MISSING ${SERVO_BENCH_INPUT})
        elseif(NOT "${${SERVO_BENCH_INPUT}}" MATCHES "^[0-9]+$")
            message(FATAL_ERROR "${SERVO_BENCH_INPUT} must be a plain non-negative decimal integer; no firmware generated.")
        endif()
    endforeach()
    if(NOT SERVO_BENCH_MISSING STREQUAL "")
        message(FATAL_ERROR "Servo bench-test build requires validated inputs; missing: ${SERVO_BENCH_MISSING}. No firmware generated.")
    endif()

    message(WARNING "SERVO_BENCH_TEST_BUILD=ON: bench-only L/R/B test firmware with the supplied common safety range; not production.")
    target_sources(${CMAKE_PROJECT_NAME} PRIVATE Application/servo_bench_test_guard.c)
    target_compile_definitions(${CMAKE_PROJECT_NAME} PRIVATE
        SERVO_BENCH_TEST_BUILD=1U
        SERVO_SAFETY_RANGE_ENABLED=1U
        SERVO_SAFETY_MIN_PULSE_US=${SERVO_BENCH_SAFETY_MIN_US}U
        SERVO_SAFETY_MAX_PULSE_US=${SERVO_BENCH_SAFETY_MAX_US}U
        WING_PRESET_CONFIGURED=0U
    )
endif()

# Remove wrong libob.a library dependency when using cpp files
list(REMOVE_ITEM CMAKE_C_IMPLICIT_LINK_LIBRARIES ob)

# Add linked libraries
target_link_libraries(${CMAKE_PROJECT_NAME}
    stm32cubemx

    # Add user defined libraries
)

# Keep CubeMX sources unchanged while routing the startup file's main reference
# to our user-owned Super Loop entry point.
target_link_options(${CMAKE_PROJECT_NAME} PRIVATE -Wl,--wrap=main)

# Retain ELF/map and also emit standard flashing formats for the selected MCU.
if(CMAKE_OBJCOPY)
    add_custom_command(TARGET ${CMAKE_PROJECT_NAME} POST_BUILD
        COMMAND ${CMAKE_OBJCOPY} -O ihex $<TARGET_FILE:${CMAKE_PROJECT_NAME}>
                ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.hex
        COMMAND ${CMAKE_OBJCOPY} -O binary $<TARGET_FILE:${CMAKE_PROJECT_NAME}>
                ${CMAKE_CURRENT_BINARY_DIR}/${CMAKE_PROJECT_NAME}.bin
        COMMENT "Generating HEX and BIN firmware images"
        VERBATIM
    )
endif()
