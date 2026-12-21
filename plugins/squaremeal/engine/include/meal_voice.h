#ifndef MEAL_VOICE_H
#define MEAL_VOICE_H
#include "meal.h"
#define PCM_BLOCK 64
#define LOGO_SOUND 11
#define VOICE_COUNT 12
extern volatile uint8_t pcm_ring_hi, pcm_cursor, pcm_write_half, pcm_filling, pcm_phase, pcm_quiet, pcm_stream_ok;
extern volatile uint8_t pcm_native;
void score_reset(void) BANKED;
void score_start(uint8_t track) BANKED;
void score_update(void) BANKED;
void score_fx_begin(void) BANKED;
void pcm_fill(void) BANKED;
#endif
