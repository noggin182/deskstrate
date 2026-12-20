// The Zero's on-board WS2812 as a status light.
#ifndef STATUS_LED_H
#define STATUS_LED_H
#include <stdint.h>
void status_led_init(void);
void status_led_set(uint8_t r, uint8_t g, uint8_t b);
#endif
