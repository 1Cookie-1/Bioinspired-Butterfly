cmake_minimum_required(VERSION 3.22)
project(butterfly_pc_tests C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

enable_testing()

add_executable(test_common_and_app
    test_common_and_app.c
    ../Common/common_time.c
    ../Application/app_scheduler.c
    ../Application/app_state.c
)
target_include_directories(test_common_and_app PRIVATE
    ../Common
    ../Application
    ../Config
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_common_and_app PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
endif()
add_test(NAME common_and_app_state COMMAND test_common_and_app)

add_executable(test_actuator ../Modules/actuator/actuator.c test_actuator.c)
target_include_directories(test_actuator PRIVATE ../Common ../Modules/actuator)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_actuator PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
endif()
add_test(NAME actuator_lifecycle COMMAND test_actuator)

# Only BSP entry points are replaced; the real application code runs on the PC.
add_executable(test_app
    test_app.c
    ../Common/common_time.c
    ../Application/app.c
    ../Application/app_state.c
    ../Application/app_scheduler.c
)
target_include_directories(test_app PRIVATE
    ../Common ../Application ../Config ../BSP/bsp_time ../BSP/bsp_pwm
)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(test_app PRIVATE -Wall -Wextra -Wpedantic -Werror -UNDEBUG)
endif()
foreach(scenario normal init_failure loop_failure early_fault)
    add_test(NAME app_${scenario} COMMAND test_app ${scenario})
endforeach()
