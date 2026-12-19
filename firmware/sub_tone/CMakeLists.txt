# Bench tool: plays a test tone from an RP2350-Zero through a PCM5100/PCM5102 I2S DAC.
# Build: cmake -B build -DPICO_SDK_PATH=<pico-sdk 2.1.1+> && cmake --build build
cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD waveshare_rp2350_zero)
include($ENV{PICO_SDK_PATH}/external/pico_sdk_import.cmake OPTIONAL RESULT_VARIABLE SDK_IMPORT)
if(NOT SDK_IMPORT)
  include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)
endif()

project(sub_tone C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(sub_tone src/main.c)
pico_generate_pio_header(sub_tone ${CMAKE_CURRENT_LIST_DIR}/src/i2s.pio)
target_link_libraries(sub_tone pico_stdlib hardware_pio hardware_clocks)
pico_enable_stdio_usb(sub_tone 1)
pico_enable_stdio_uart(sub_tone 0)
pico_add_extra_outputs(sub_tone)
