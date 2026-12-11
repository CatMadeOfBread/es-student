cmake_minimum_required(VERSION 3.15)
set(PICO_BOARD pico)
include(pico_sdk_import.cmake)
project(501_weather C CXX ASM)
pico_sdk_init()

add_subdirectory(../libs/interfaces interfaces)
add_subdirectory(../libs/ili9341 ili9341)
add_subdirectory(../libs/display display)
add_subdirectory(../libs/bme280-driver bme280-driver)

add_executable(501_weather main.c sensor.c
    ../431-display/platform/platform.c
    ../431-display/middleware/middleware.c)
target_include_directories(501_weather PRIVATE ../431-display)
target_link_libraries(501_weather PRIVATE
    pico_stdlib hardware_i2c hardware_spi pif ili9341 display bme280_driver)
target_compile_options(501_weather PRIVATE -Wall -Wextra)
pico_enable_stdio_usb(501_weather 1)
pico_enable_stdio_uart(501_weather 0)
pico_add_extra_outputs(501_weather)
