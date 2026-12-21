#pragma bank 255
#include "meal_voice.h"

BANKREF_EXTERN(score_title)
BANKREF_EXTERN(score_room)
extern const uint8_t score_title[], score_room[];
void pcm_copy_banked(int8_t *dest, const int8_t *src, uint8_t n, uint8_t bank) NONBANKED;

static const uint8_t *base, *next;
static uint8_t bank, event[5], last_note[3], running, last_clock, half_frame;
static uint8_t wave_ready, title_track;
static const uint8_t waveform[16] = {
    0x89,0xab,0xcd,0xdd,0xdd,0xdc,0xba,0x98,
    0x76,0x54,0x32,0x22,0x22,0x23,0x45,0x67
};
/* MIDI 31..96 in wave-channel period units. */
static const uint16_t periods[] = {
  1337, 1262, 1192, 1125, 1062, 1002, 946, 893, 843, 795, 751, 709,
  669, 631, 596, 562, 531, 501, 473, 446, 421, 398, 375, 354,
  334, 316, 298, 281, 265, 250, 236, 223, 211, 199, 188, 177,
  167, 158, 149, 141, 133, 125, 118, 112, 105, 99, 94, 89,
  84, 79, 74, 70, 66, 63, 59, 56, 53, 50, 47, 44,
  42, 39, 37, 35, 33, 31,
};

void score_reset(void) BANKED {
  running = wave_ready = 0;
  last_note[0] = last_note[1] = last_note[2] = 255;
}

void score_start(uint8_t track) BANKED {
  title_track = !track;
  base = track ? score_room : score_title;
  bank = track ? BANK(score_room) : BANK(score_title);
  next = base;
  event[0] = half_frame = 0;
  last_clock = (uint8_t)sys_time;
  running = 1;
}

void score_fx_begin(void) BANKED {
  wave_ready = 0;
}

static void pulse(uint8_t part, uint8_t note) {
  if (last_note[part] == note) return;
  last_note[part] = note;
  /* The pulse divider bottoms out at 64 Hz. Preserve the pitch class
   * on its octave when borrowing the title's low wave bass for an effect. */
  if (note && note < 36) note += 12;
  uint16_t freq = note ? 2048u - 2u * periods[note - 31] : 0;
  if (part == 0) {
    NR12_REG = note ? 0x38 : 0;
    if (note) { NR13_REG = freq; NR14_REG = 0x80 | (uint8_t)(freq >> 8); }
  } else {
    NR22_REG = note ? 0x28 : 0;
    if (note) { NR23_REG = freq; NR24_REG = 0x80 | (uint8_t)(freq >> 8); }
  }
}

void score_update(void) BANKED {
  if (!running) return;
  uint8_t now = (uint8_t)sys_time;
  uint16_t elapsed = (uint8_t)(now - last_clock) + (uint16_t)half_frame;
  last_clock = now;
  half_frame = elapsed & 1;
  uint8_t ticks = elapsed >> 1;
  while (!event[0] || ticks >= event[0]) {
    ticks -= event[0];
    pcm_copy_banked((int8_t *)event, (const int8_t *)next, sizeof(event), bank);
    if (!event[0]) { next = base; continue; }
    next += sizeof(event);
  }
  event[0] -= ticks;
  if (TAC_REG & 4) {
    /* Original effects borrow the wave channel. The melody and bass keep
     * playing on the pulses until the last queued effect finishes. */
    pulse(0, event[1]); pulse(1, event[2]);
    return;
  }
  /* The title opens on a 55 Hz sub-bass. It needs the smooth wave
   * voice. In the dungeon that voice carries the upper melody. */
  uint8_t wave_note = title_track ? event[2] : event[1];
  /* Master gain can follow the isolated, zero-centered wave bass without
   * moving the DC bias of a connected pulse. Hold its value under chords. */
  if (title_track && !event[1] && !event[3]) {
    uint8_t gain = event[4];
    NR50_REG = gain | (gain << 4);
  } else if (!title_track || (!last_note[0] && !last_note[1])) NR50_REG = 0x77;
  pulse(0, title_track ? event[1] : event[2]);
  pulse(1, event[3]);
  if (!wave_ready) {
    NR30_REG = 0;
    volatile uint8_t *ram = (volatile uint8_t *)0xff30;
    for (uint8_t i = 0; i != 16; ++i) ram[i] = waveform[i];
    NR30_REG = 0x80;
    NR32_REG = 0;
    NR34_REG = 0x80;
    last_note[2] = 255;
    wave_ready = 1;
  }
  if (last_note[2] != wave_note) {
    last_note[2] = wave_note;
    if (!wave_note) { NR32_REG = 0; return; }
    uint16_t freq = 2048u - periods[wave_note - 31];
    NR33_REG = freq;
    NR34_REG = (uint8_t)(freq >> 8);
    NR32_REG = 0x20;
  }
}
