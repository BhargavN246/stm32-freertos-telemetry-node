cmake_minimum_required(VERSION 3.16)
project(stm32_freertos_telemetry_node C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

add_library(telemetry_core STATIC
    firmware/core/ring_buffer.c
    firmware/core/crc16.c
    firmware/core/telemetry_protocol.c
    firmware/core/anomaly.c
    firmware/core/sensor_math.c
)

target_include_directories(telemetry_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/firmware/core
)

target_compile_options(telemetry_core PRIVATE
    -Wall -Wextra -Wpedantic -Werror
)

enable_testing()

foreach(test_name test_ring_buffer test_protocol test_anomaly)
    add_executable(${test_name} tests/${test_name}.c)
    target_link_libraries(${test_name} PRIVATE telemetry_core m)
    target_compile_options(${test_name} PRIVATE -Wall -Wextra -Wpedantic -Werror)
    add_test(NAME ${test_name} COMMAND ${test_name})
endforeach()
