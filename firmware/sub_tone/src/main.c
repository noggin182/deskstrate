// sub_tone: bench test for the sub board's RP2350-Zero + PCM5100 (or PCM5102) DAC.
//
// Plays a 440 Hz sine at about -12 dBFS, 48 kHz 16-bit stereo, over I2S:
//   2 s left only, 2 s right only, 2 s both, repeating.
// Wiring (Zero -> DAC breakout): 3V3 -> VIN, GND -> GND, GP2 -> BCK, GP3 -> WSEL/LRCK,
// GP4 -> DIN. Leave the DAC's SCK/MCLK unconnected or grounded (it makes its own clock
// from BCK). Listen on the breakout's 3.5 mm jack.
// USB serial (any terminal) prints which channel is playing.

#include <math.h>
#include <stdio.h>

#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "pico/stdlib.h"
#include "i2s.pio.h"

#define PIN_BCK 2   // LRCK must be PIN_BCK + 1
#define PIN_DIN 4
#define SAMPLE_RATE 48000u
#define TONE_HZ 440.0f
#define AMPLITUDE 8192.0f   // about -12 dBFS of 32767
#define TABLE_BITS 10
#define TABLE_SIZE (1u << TABLE_BITS)

static int16_t sine_table[TABLE_SIZE];

int main(void) {
    // 153.6 MHz = 48 kHz x 32 BCLK x 2 cycles x 50, so the PIO divider is a whole
    // number and BCLK has no fractional jitter for the DAC's PLL to chase.
    set_sys_clock_khz(153600, true);
    stdio_init_all();

    for (uint i = 0; i < TABLE_SIZE; i++) {
        sine_table[i] = (int16_t)lrintf(AMPLITUDE * sinf(2.0f * (float)M_PI * i / TABLE_SIZE));
    }

    PIO pio = pio0;
    uint sm = pio_claim_unused_sm(pio, true);
    uint offset = pio_add_program(pio, &i2s_out_program);
    i2s_out_program_init(pio, sm, offset, PIN_DIN, PIN_BCK, SAMPLE_RATE);

    const uint32_t phase_step = (uint32_t)((double)TONE_HZ / SAMPLE_RATE * 4294967296.0);
    uint32_t phase = 0;
    static const char *const names[] = {"left", "right", "both"};
    uint32_t frame = 0;
    uint mode = 2;

    for (;;) {
        if (frame % (SAMPLE_RATE * 2u) == 0) {
            mode = (mode + 1) % 3;
            printf("sub_tone: %s (sys %lu Hz)\n", names[mode],
                   (unsigned long)clock_get_hz(clk_sys));
        }
        int16_t s = sine_table[phase >> (32 - TABLE_BITS)];
        phase += phase_step;
        uint16_t l = (mode != 1) ? (uint16_t)s : 0;
        uint16_t r = (mode != 0) ? (uint16_t)s : 0;
        pio_sm_put_blocking(pio, sm, ((uint32_t)l << 16) | r);
        frame++;
    }
}
