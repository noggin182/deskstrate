// TinyUSB configuration for the sub's speaker board (firmware/sub).
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#define CFG_TUSB_RHPORT0_MODE   (OPT_MODE_DEVICE | OPT_MODE_FULL_SPEED)
// No RTOS: the DAC refill runs in a DMA interrupt and reads the audio FIFO directly
// (single producer, single consumer), so the FIFOs must not use mutexes.
#undef CFG_TUSB_OS   // the Pico SDK sets OPT_OS_PICO on the command line
#define CFG_TUSB_OS             OPT_OS_NONE
#define CFG_TUSB_DEBUG          0
#define CFG_TUD_ENABLED         1
#define CFG_TUD_MAX_SPEED       OPT_MODE_FULL_SPEED
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN      __attribute__((aligned(4)))
#define CFG_TUD_ENDPOINT0_SIZE  64

// macOS wants a 3-byte feedback endpoint at full speed, Windows and Linux 4 bytes.
#define CFG_QUIRK_OS_GUESSING   1

//------------- Classes -------------//
#define CFG_TUD_AUDIO           1
#define CFG_TUD_HID             1
#define CFG_TUD_CDC             0
#define CFG_TUD_MSC             0
#define CFG_TUD_MIDI            0
#define CFG_TUD_VENDOR          0
#define CFG_TUD_HID_EP_BUFSIZE  64

//------------- Audio -------------//
// Length of the audio function's descriptors (usb_descriptors.c builds them).
#define SUB_AUDIO_DESC_LEN (TUD_AUDIO_DESC_IAD_LEN \
  + TUD_AUDIO_DESC_STD_AC_LEN \
  + TUD_AUDIO_DESC_CS_AC_LEN \
  + TUD_AUDIO_DESC_CLK_SRC_LEN \
  + TUD_AUDIO_DESC_INPUT_TERM_LEN \
  + TUD_AUDIO_DESC_OUTPUT_TERM_LEN \
  + TUD_AUDIO_DESC_FEATURE_UNIT_TWO_CHANNEL_LEN \
  + TUD_AUDIO_DESC_STD_AS_INT_LEN \
  + TUD_AUDIO_DESC_STD_AS_INT_LEN \
  + TUD_AUDIO_DESC_CS_AS_INT_LEN \
  + TUD_AUDIO_DESC_TYPE_I_FORMAT_LEN \
  + TUD_AUDIO_DESC_STD_AS_ISO_EP_LEN \
  + TUD_AUDIO_DESC_CS_AS_ISO_EP_LEN \
  + TUD_AUDIO_DESC_STD_AS_ISO_FB_EP_LEN)

// One format: 48 kHz stereo, 24-bit samples in 32-bit slots (matches the Mac bridge).
#define SUB_SAMPLE_RATE                                 48000
#define CFG_TUD_AUDIO_FUNC_1_DESC_LEN                   SUB_AUDIO_DESC_LEN
#define CFG_TUD_AUDIO_ENABLE_FEEDBACK_FORMAT_CORRECTION 0
#define CFG_TUD_AUDIO_FUNC_1_MAX_SAMPLE_RATE            SUB_SAMPLE_RATE
#define CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX              2
#define CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_RX      4
#define CFG_TUD_AUDIO_FUNC_1_RESOLUTION_RX              24
#define CFG_TUD_AUDIO_ENABLE_EP_OUT                     1
#define CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX \
  TUD_AUDIO_EP_SIZE(CFG_TUD_AUDIO_FUNC_1_MAX_SAMPLE_RATE, \
                    CFG_TUD_AUDIO_FUNC_1_N_BYTES_PER_SAMPLE_RX, CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX)
// 8 ms of audio. Asynchronous feedback (FIFO count) steers the host to keep it half full.
#define CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ           (8 * CFG_TUD_AUDIO_FUNC_1_EP_OUT_SZ_MAX)
#define CFG_TUD_AUDIO_ENABLE_FEEDBACK_EP                1
#define CFG_TUD_AUDIO_FUNC_1_N_AS_INT                   1
#define CFG_TUD_AUDIO_FUNC_1_CTRL_BUF_SZ                64

#endif
