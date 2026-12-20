// firmware/sub: the sub's speaker board. An RP2350-Zero shows up as a USB sound card
// ("Deskstrate Speakers": UAC2 stereo speaker, 48 kHz, 24-bit, asynchronous feedback)
// plus a vendor HID interface, and plays the audio through a PCM5100 I2S DAC.
// Wiring and LED colours: README.md.

#include <string.h>

#include "audio_out.h"
#include "hardware/clocks.h"
#include "pico/stdlib.h"
#include "quirk_os_guessing.h"
#include "status_led.h"
#include "tusb.h"
#include "usb_descriptors.h"

#define VOLUME_MIN_DB256 (-96 * 256)   // same range as the Mac bridge
#define VOLUME_RES_DB256 (256 / 2)     // 0.5 dB steps

static bool streaming;
static bool mute_master;
static int16_t volume_master;   // 1/256 dB

//--------------------------------------------------------------------+
// Main
//--------------------------------------------------------------------+
static void status_task(void);
static void hid_task(void);

int main(void) {
  // 153.6 MHz = 48 kHz x 64 BCLK x 2 PIO cycles x 25: a whole-number I2S divider, so
  // BCLK has no fractional jitter for the DAC's PLL. USB keeps its own 48 MHz PLL.
  set_sys_clock_khz(153600, true);

  status_led_init();
  audio_out_init();
  tusb_rhport_init_t dev_init = {.role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_AUTO};
  tusb_init(0, &dev_init);

  for (;;) {
    tud_task();
    status_task();
    hid_task();
  }
}

// LED: dim red = not connected to a host, blue = connected, green = playing,
// amber = stream open but waiting for audio, off = host asleep.
static void status_task(void) {
  if (tud_suspended()) {
    status_led_set(0, 0, 0);
  } else if (!tud_mounted()) {
    status_led_set(8, 0, 0);
  } else if (audio_out_playing()) {
    status_led_set(0, 10, 0);
  } else if (streaming) {
    status_led_set(10, 4, 0);
  } else {
    // Blue pulses twice a second, so a frozen LED means the firmware has hung.
    bool on = (to_ms_since_boot(get_absolute_time()) / 250) & 1;
    status_led_set(0, 0, on ? 10 : 2);
  }
}

// Status report every 100 ms, for bench testing.
static void hid_task(void) {
  static uint32_t last_ms;
  uint32_t now = to_ms_since_boot(get_absolute_time());
  if (now - last_ms < 100 || !tud_hid_ready()) return;
  last_ms = now;
  sub_status_report_t r = {
      .sample_rate = SUB_SAMPLE_RATE,
      .streaming = streaming,
      .muted = mute_master,
      .volume_db256 = volume_master,
      .fifo_bytes = (uint16_t)tud_audio_available(),
      .fifo_size = CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ,
      .underruns = audio_out_underruns(),
  };
  tud_hid_report(SUB_HID_REPORT_STATUS, &r, sizeof r);
}

//--------------------------------------------------------------------+
// Device state
//--------------------------------------------------------------------+
void tud_umount_cb(void) {
  streaming = false;
  audio_out_set_streaming(false);
}

void tud_suspend_cb(bool remote_wakeup_en) {
  (void)remote_wakeup_en;
  streaming = false;
  audio_out_set_streaming(false);
}

//--------------------------------------------------------------------+
// Audio class requests
//--------------------------------------------------------------------+
static bool clock_get(uint8_t rhport, audio_control_request_t const *req) {
  if (req->bControlSelector == AUDIO_CS_CTRL_SAM_FREQ) {
    if (req->bRequest == AUDIO_CS_REQ_CUR) {
      audio_control_cur_4_t cur = {(int32_t)tu_htole32(SUB_SAMPLE_RATE)};
      return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)req, &cur, sizeof cur);
    }
    if (req->bRequest == AUDIO_CS_REQ_RANGE) {
      audio_control_range_4_n_t(1) range = {.wNumSubRanges = tu_htole16(1)};
      range.subrange[0].bMin = (int32_t)SUB_SAMPLE_RATE;
      range.subrange[0].bMax = (int32_t)SUB_SAMPLE_RATE;
      range.subrange[0].bRes = 0;
      return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)req, &range, sizeof range);
    }
  } else if (req->bControlSelector == AUDIO_CS_CTRL_CLK_VALID && req->bRequest == AUDIO_CS_REQ_CUR) {
    audio_control_cur_1_t valid = {.bCur = 1};
    return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)req, &valid, sizeof valid);
  }
  return false;
}

static bool feature_get(uint8_t rhport, audio_control_request_t const *req) {
  if (req->bChannelNumber != 0) return false;   // master controls only
  if (req->bControlSelector == AUDIO_FU_CTRL_MUTE && req->bRequest == AUDIO_CS_REQ_CUR) {
    audio_control_cur_1_t m = {.bCur = mute_master};
    return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)req, &m, sizeof m);
  }
  if (req->bControlSelector == AUDIO_FU_CTRL_VOLUME) {
    if (req->bRequest == AUDIO_CS_REQ_RANGE) {
      audio_control_range_2_n_t(1) range = {.wNumSubRanges = tu_htole16(1)};
      range.subrange[0].bMin = tu_htole16(VOLUME_MIN_DB256);
      range.subrange[0].bMax = tu_htole16(0);
      range.subrange[0].bRes = tu_htole16(VOLUME_RES_DB256);
      return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)req, &range, sizeof range);
    }
    if (req->bRequest == AUDIO_CS_REQ_CUR) {
      audio_control_cur_2_t v = {.bCur = tu_htole16(volume_master)};
      return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)req, &v, sizeof v);
    }
  }
  return false;
}

static bool feature_set(audio_control_request_t const *req, uint8_t const *buf) {
  if (req->bChannelNumber != 0 || req->bRequest != AUDIO_CS_REQ_CUR) return false;
  if (req->bControlSelector == AUDIO_FU_CTRL_MUTE) {
    TU_VERIFY(req->wLength == sizeof(audio_control_cur_1_t));
    mute_master = ((audio_control_cur_1_t const *)buf)->bCur != 0;
    audio_out_set_mute(mute_master);
    return true;
  }
  if (req->bControlSelector == AUDIO_FU_CTRL_VOLUME) {
    TU_VERIFY(req->wLength == sizeof(audio_control_cur_2_t));
    int16_t v = (int16_t)tu_le16toh(((audio_control_cur_2_t const *)buf)->bCur);
    if (v > 0) v = 0;
    if (v < VOLUME_MIN_DB256) v = VOLUME_MIN_DB256;
    volume_master = v;
    audio_out_set_volume(v);
    return true;
  }
  return false;
}

bool tud_audio_get_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request) {
  audio_control_request_t const *req = (audio_control_request_t const *)p_request;
  if (req->bEntityID == UAC2_ENTITY_CLOCK) return clock_get(rhport, req);
  if (req->bEntityID == UAC2_ENTITY_FEATURE_UNIT) return feature_get(rhport, req);
  return false;
}

bool tud_audio_set_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request, uint8_t *buf) {
  (void)rhport;
  audio_control_request_t const *req = (audio_control_request_t const *)p_request;
  if (req->bEntityID == UAC2_ENTITY_FEATURE_UNIT) return feature_set(req, buf);
  if (req->bEntityID == UAC2_ENTITY_CLOCK && req->bControlSelector == AUDIO_CS_CTRL_SAM_FREQ &&
      req->bRequest == AUDIO_CS_REQ_CUR && req->wLength == sizeof(audio_control_cur_4_t)) {
    // Only 48 kHz is offered; Windows still sets it. Accept that, refuse anything else.
    return (uint32_t)((audio_control_cur_4_t const *)buf)->bCur == SUB_SAMPLE_RATE;
  }
  return false;
}

bool tud_audio_set_itf_cb(uint8_t rhport, tusb_control_request_t const *p_request) {
  (void)rhport;
  uint8_t itf = tu_u16_low(tu_le16toh(p_request->wIndex));
  uint8_t alt = tu_u16_low(tu_le16toh(p_request->wValue));
  if (itf == ITF_NUM_AUDIO_STREAMING) {
    streaming = alt != 0;
    audio_out_set_streaming(streaming);
  }
  return true;
}

bool tud_audio_set_itf_close_EP_cb(uint8_t rhport, tusb_control_request_t const *p_request) {
  (void)rhport;
  uint8_t itf = tu_u16_low(tu_le16toh(p_request->wIndex));
  uint8_t alt = tu_u16_low(tu_le16toh(p_request->wValue));
  if (itf == ITF_NUM_AUDIO_STREAMING && alt == 0) {
    streaming = false;
    audio_out_set_streaming(false);
  }
  return true;
}

void tud_audio_feedback_params_cb(uint8_t func_id, uint8_t alt_itf, audio_feedback_params_t *p) {
  (void)func_id;
  (void)alt_itf;
  p->method = AUDIO_FEEDBACK_METHOD_FIFO_COUNT;
  p->sample_freq = SUB_SAMPLE_RATE;
}

bool tud_audio_feedback_format_correction_cb(uint8_t func_id) {
  (void)func_id;
  return tud_speed_get() == TUSB_SPEED_FULL && quirk_os_guessing_get() == QUIRK_OS_GUESSING_OSX;
}

//--------------------------------------------------------------------+
// HID (no host-to-device reports yet; ring control is still to be designed)
//--------------------------------------------------------------------+
uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type,
                               uint8_t *buffer, uint16_t reqlen) {
  (void)itf;
  (void)report_type;
  if (report_id != SUB_HID_REPORT_STATUS || reqlen < sizeof(sub_status_report_t)) return 0;
  sub_status_report_t r = {
      .sample_rate = SUB_SAMPLE_RATE,
      .streaming = streaming,
      .muted = mute_master,
      .volume_db256 = volume_master,
      .fifo_bytes = (uint16_t)tud_audio_available(),
      .fifo_size = CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ,
      .underruns = audio_out_underruns(),
  };
  memcpy(buffer, &r, sizeof r);
  return sizeof r;
}

void tud_hid_set_report_cb(uint8_t itf, uint8_t report_id, hid_report_type_t report_type,
                           uint8_t const *buffer, uint16_t bufsize) {
  (void)itf;
  (void)report_id;
  (void)report_type;
  (void)buffer;
  (void)bufsize;
}
