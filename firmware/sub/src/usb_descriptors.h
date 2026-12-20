// USB descriptors for the sub's speaker board: UAC2 stereo speaker with an
// asynchronous feedback endpoint, plus a vendor HID interface.
#ifndef USB_DESCRIPTORS_H
#define USB_DESCRIPTORS_H

#include "tusb.h"

enum {
  ITF_NUM_AUDIO_CONTROL = 0,
  ITF_NUM_AUDIO_STREAMING,
  ITF_NUM_HID,
  ITF_NUM_TOTAL
};

// Audio entity IDs
#define UAC2_ENTITY_INPUT_TERMINAL  0x01
#define UAC2_ENTITY_FEATURE_UNIT    0x02
#define UAC2_ENTITY_OUTPUT_TERMINAL 0x03
#define UAC2_ENTITY_CLOCK           0x04

// SUB_AUDIO_DESC_LEN lives in tusb_config.h (the audio driver needs it).


// HID reports (vendor page). Ring control is still to be designed; for now the
// interface carries a status report for bench testing.
#define SUB_HID_REPORT_STATUS 1

typedef struct __attribute__((packed)) {
  uint32_t sample_rate;
  uint8_t  streaming;      // 1 while the host has the stream open
  uint8_t  muted;          // master mute from the host
  int16_t  volume_db256;   // master volume, 1/256 dB (0 = full scale)
  uint16_t fifo_bytes;     // audio waiting in the USB FIFO
  uint16_t fifo_size;
  uint32_t underruns;      // times the DAC ran out of audio while streaming
} sub_status_report_t;

#endif
