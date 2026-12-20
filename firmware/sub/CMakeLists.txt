# Sub's speaker board: RP2350-Zero as a USB sound card (UAC2 speaker + HID) feeding a
# PCM5100/PCM5102 I2S DAC. Build:
#   cmake -B build -DPICO_SDK_PATH=<pico-sdk 2.1.1+, with lib/tinyusb> && cmake --build build
cmake_minimum_required(VERSION 3.13)

set(PICO_BOARD waveshare_rp2350_zero)
if(DEFINED ENV{PICO_SDK_PATH} AND NOT PICO_SDK_PATH)
  set(PICO_SDK_PATH $ENV{PICO_SDK_PATH})
endif()
include(${PICO_SDK_PATH}/external/pico_sdk_import.cmake)

project(sub C CXX ASM)
set(CMAKE_C_STANDARD 11)
pico_sdk_init()

add_executable(sub
  src/main.c
  src/audio_out.c
  src/status_led.c
  src/usb_descriptors.c
  src/quirk_os_guessing.c
)
pico_generate_pio_header(sub ${CMAKE_CURRENT_LIST_DIR}/src/i2s.pio)
pico_generate_pio_header(sub ${CMAKE_CURRENT_LIST_DIR}/src/ws2812.pio)
target_include_directories(sub PRIVATE
  ${CMAKE_CURRENT_LIST_DIR}/src
  ${CMAKE_CURRENT_LIST_DIR}/../../components/usb_ids/include
)
target_link_libraries(sub
  pico_stdlib pico_unique_id hardware_pio hardware_dma hardware_clocks
  tinyusb_device
)
pico_add_extra_outputs(sub)
