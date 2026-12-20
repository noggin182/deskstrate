// I2S output to the DAC, fed by DMA from the USB audio FIFO.
#ifndef AUDIO_OUT_H
#define AUDIO_OUT_H

#include <stdbool.h>
#include <stdint.h>

void audio_out_init(void);
void audio_out_set_streaming(bool on);   // host opened / closed the stream
void audio_out_set_mute(bool muted);
void audio_out_set_volume(int16_t db256); // 1/256 dB, <= 0
uint32_t audio_out_underruns(void);
bool audio_out_playing(void);            // streaming and buffered enough to play

#endif
