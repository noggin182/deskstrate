#include "status_led.h"

#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "ws2812.pio.h"

static PIO pio = pio1;
static uint sm;
static uint32_t last = 0xFFFFFFFFu;

void status_led_init(void) {
  sm = pio_claim_unused_sm(pio, true);
  uint offset = pio_add_program(pio, &ws2812_program);
  ws2812_program_init(pio, sm, offset, PICO_DEFAULT_WS2812_PIN, 800000.0f);
}

void status_led_set(uint8_t r, uint8_t g, uint8_t b) {
  // The Zero's LED takes RGB order (most WS2812s are GRB); see the README if colours look swapped.
  uint32_t rgb = ((uint32_t)r << 16) | ((uint32_t)g << 8) | b;
  if (rgb == last) return;
  last = rgb;
  pio_sm_put_blocking(pio, sm, rgb << 8u);
}
