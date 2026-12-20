// I2S output to the PCM5100: two DMA channels ping-pong 1 ms buffers into the PIO.
// When one finishes, its interrupt refills it from TinyUSB's audio FIFO, applying the
// host's volume and mute. The DAC's clock is ours (asynchronous USB audio): TinyUSB's
// feedback endpoint (FIFO-count method) tells the host to send a little more or less
// so the FIFO stays about half full.

#include "audio_out.h"

#include <math.h>
#include <string.h>

#include "hardware/dma.h"
#include "hardware/irq.h"
#include "hardware/pio.h"
#include "i2s.pio.h"
#include "tusb.h"

#define PIN_BCK 2   // LRCK is PIN_BCK + 1
#define PIN_DIN 4
#define FRAMES_PER_BUF (SUB_SAMPLE_RATE / 1000)   // 1 ms
#define WORDS_PER_BUF (FRAMES_PER_BUF * 2)
#define BYTES_PER_BUF (WORDS_PER_BUF * 4)

static uint32_t buf[2][WORDS_PER_BUF] __attribute__((aligned(4)));
static int dma_ch[2];
static PIO pio = pio0;
static uint sm;

static volatile bool streaming;
static volatile bool primed;          // enough audio buffered to start playing
static volatile bool muted;
static volatile int32_t gain_q16 = 1 << 16;
static volatile uint32_t underruns;

static void fill(uint32_t *dst) {
  if (!streaming) {
    primed = false;
  } else if (!primed && tud_audio_available() >= CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ / 2) {
    primed = true;   // start once half full, the level the feedback aims for
  }
  if (!primed) {
    memset(dst, 0, BYTES_PER_BUF);
    return;
  }
  uint32_t got = tud_audio_read(dst, BYTES_PER_BUF);
  if (got < BYTES_PER_BUF) {
    memset((uint8_t *)dst + (got & ~3u), 0, BYTES_PER_BUF - (got & ~3u));
    underruns++;
    primed = false;   // wait for the FIFO to refill before playing again
  }
  if (muted) {
    memset(dst, 0, BYTES_PER_BUF);
    return;
  }
  int32_t g = gain_q16;
  if (g != 1 << 16) {
    for (int i = 0; i < WORDS_PER_BUF; i++) {
      int32_t s = (int32_t)dst[i];
      dst[i] = (uint32_t)(int32_t)(((int64_t)s * g) >> 16) & 0xFFFFFF00u;
    }
  }
}

static void dma_irq(void) {
  for (int i = 0; i < 2; i++) {
    if (dma_channel_get_irq0_status(dma_ch[i])) {
      dma_channel_acknowledge_irq0(dma_ch[i]);
      fill(buf[i]);
      dma_channel_set_read_addr(dma_ch[i], buf[i], false);   // re-armed; the other chains to it
    }
  }
}

void audio_out_init(void) {
  sm = pio_claim_unused_sm(pio, true);
  uint offset = pio_add_program(pio, &i2s_out_program);
  i2s_out_program_init(pio, sm, offset, PIN_DIN, PIN_BCK, SUB_SAMPLE_RATE);

  dma_ch[0] = dma_claim_unused_channel(true);
  dma_ch[1] = dma_claim_unused_channel(true);
  for (int i = 0; i < 2; i++) {
    dma_channel_config c = dma_channel_get_default_config(dma_ch[i]);
    channel_config_set_transfer_data_size(&c, DMA_SIZE_32);
    channel_config_set_read_increment(&c, true);
    channel_config_set_write_increment(&c, false);
    channel_config_set_dreq(&c, pio_get_dreq(pio, sm, true));
    channel_config_set_chain_to(&c, dma_ch[i ^ 1]);
    dma_channel_configure(dma_ch[i], &c, &pio->txf[sm], buf[i], WORDS_PER_BUF, false);
    dma_channel_set_irq0_enabled(dma_ch[i], true);
  }
  memset(buf, 0, sizeof buf);
  irq_add_shared_handler(DMA_IRQ_0, dma_irq, PICO_SHARED_IRQ_HANDLER_DEFAULT_ORDER_PRIORITY);
  irq_set_enabled(DMA_IRQ_0, true);
  dma_channel_start(dma_ch[0]);
}

void audio_out_set_streaming(bool on) { streaming = on; }
void audio_out_set_mute(bool m) { muted = m; }

void audio_out_set_volume(int16_t db256) {
  if (db256 >= 0) {
    gain_q16 = 1 << 16;
  } else {
    gain_q16 = (int32_t)lrintf(65536.0f * powf(10.0f, (float)db256 / 256.0f / 20.0f));
  }
}

uint32_t audio_out_underruns(void) { return underruns; }
bool audio_out_playing(void) { return streaming && primed; }
