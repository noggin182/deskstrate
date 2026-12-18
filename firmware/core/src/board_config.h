// Core pin map for the diymore ESP32-S3 Mini.
// Shared modules (ddc, swd) take pins as arguments; only core app code includes this.
#pragma once

#include "driver/gpio.h"

namespace board {

// diymore ESP32-S3 Mini (Waveshare ESP32-S3-Zero layout).
// Chip confirmed: ESP32-S3FH4R2 (4MB flash, 2MB PSRAM).
// Pins below VERIFIED on the wired core (confirmed 2026-10-26).
// Avoid 0 (BOOT), 3/45/46 (strapping), 19/20 (USB), 21 (RGB LED, the status LED). 43/44 (TX/RX)
// are free for the backplane: the console is on USB Serial/JTAG.
inline constexpr const char *kName = "ESP32-S3 Mini";

// DDC1 is SDA 11 / SCL 12 (the reverse of DDC2's order): an I2C scan found the monitor
// only with these roles (2026-10-26).
inline constexpr gpio_num_t kDdc1Sda = GPIO_NUM_11;
inline constexpr gpio_num_t kDdc1Scl = GPIO_NUM_12;
inline constexpr gpio_num_t kDdc2Sda = GPIO_NUM_10;
inline constexpr gpio_num_t kDdc2Scl = GPIO_NUM_9;

// Hub 1 = HID, hub 2 = media.
inline constexpr gpio_num_t kHidSwclk = GPIO_NUM_1;
inline constexpr gpio_num_t kHidSwdio = GPIO_NUM_5;
inline constexpr gpio_num_t kMediaSwclk = GPIO_NUM_6;
inline constexpr gpio_num_t kMediaSwdio = GPIO_NUM_4;

// The backplane UART to the host links (backplane.h): TX to every link's RX; RX from
// every link's open-drain TX, internal pull-ups only (115200 baud).
inline constexpr gpio_num_t kBackplaneTx = GPIO_NUM_43;
inline constexpr gpio_num_t kBackplaneRx = GPIO_NUM_44;

// I2S (mixer.h): the brain is the master. BCLK and WS go to both host links and the
// DAC (PCM5100 BCK / LCK); each link's data comes in on its own pin; the mix goes to
// the DAC's DIN. GPIO3 is a strapping pin, so it carries BCLK, which only we drive.
inline constexpr gpio_num_t kI2sBclk = GPIO_NUM_3;
inline constexpr gpio_num_t kI2sWs = GPIO_NUM_2;
inline constexpr gpio_num_t kI2sMacIn = GPIO_NUM_7;
inline constexpr gpio_num_t kI2sPcIn = GPIO_NUM_8;
inline constexpr gpio_num_t kI2sOut = GPIO_NUM_13;

// The board's own WS2812 RGB LED is the status LED (status_led.h).
inline constexpr gpio_num_t kStatusLed = GPIO_NUM_21;


}  // namespace board
