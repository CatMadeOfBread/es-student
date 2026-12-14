cmake_minimum_required(VERSION 3.15)

set(PICO_BOARD pico)
include(pico_sdk_import.cmake)
project(511_weather_station C CXX ASM)
pico_sdk_init()

add_compile_options(-Wall -Wextra)
add_compile_definitions(PICO_STDIO_USB_STDOUT_TIMEOUT_US=10000)
add_subdirectory(../libs/interfaces interfaces)
add_subdirectory(../libs/stdio-text-protocol stdio-text-protocol)
add_subdirectory(../libs/api api)
add_subdirectory(../libs/ili9341 ili9341)
add_subdirectory(../libs/display display)
add_subdirectory(../libs/bme280-driver bme280-driver)

add_library(weather_platform STATIC platform/platform.c)
target_include_directories(weather_platform PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(weather_platform PUBLIC pif pico_stdlib PRIVATE hardware_i2c hardware_spi)

add_library(weather_middleware STATIC middleware/middleware.c)
target_include_directories(weather_middleware PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(weather_middleware PUBLIC ili9341 bme280_driver)

add_executable(${PROJECT_NAME}
    main.c api-callbacks.c api-parser/api-parser.c
    clock/clock.c ui/ui.c weather/weather.c)
target_link_libraries(${PROJECT_NAME} PRIVATE api weather_platform weather_middleware display)
pico_enable_stdio_usb(${PROJECT_NAME} 1)
pico_enable_stdio_uart(${PROJECT_NAME} 0)
pico_add_extra_outputs(${PROJECT_NAME})
