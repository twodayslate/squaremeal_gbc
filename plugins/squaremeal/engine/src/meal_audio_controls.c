#pragma bank 255
#include "meal_voice.h"
#include "actor.h"
#include "projectiles.h"
#include <string.h>

typedef struct {
  uint8_t bank;
  const int8_t *data;
  uint16_t size;
} PcmPage;
#include "pcm_index.h"

typedef struct {
  uint8_t page, end, active;
  uint16_t offset;
} Voice;
static Voice voices[VOICE_COUNT + 2];
static uint8_t bg_track, last_music_on, effects_pending;
static uint16_t intro_blocks, intro_ticks;
uint8_t recorded_music;
static uint8_t intro_clock, native_started;
static void start_native_effects(void);
static void prepare_native(void);
static uint8_t idle_halves, fraction_error;
static void enable_output(void);
int8_t *pcm_output, *pcm_sum, *pcm_add_dest;
const int8_t *pcm_add_src;
uint8_t pcm_add_count, pcm_mix_step;
static uint8_t mix_shift, mix_samples;
void pcm_detect_stream(void) NONBANKED;
void pcm_start_clock(void) NONBANKED;
void pcm_add_banked(uint8_t bank) NONBANKED;
void pcm_pair_banked(uint8_t bank) NONBANKED;
void pcm_copy_banked(int8_t *dest, const int8_t *src, uint8_t n, uint8_t bank) NONBANKED;
#include "meal_mix.h"

/* The native renderer owns its separate VM arena. These audio workspaces
 * use the otherwise idle actor array and fit at any page alignment. */
typedef char BuffersFit[(sizeof(actors) >= 255 + 768 + 128) ? 1 : -1];

typedef char AudioStackFits[(sizeof(projectile_t) * MAX_PROJECTILES >= 192) ? 1 : -1];

static void rewind_voice(uint8_t id) {
  voices[id].page = first_page[id];
  voices[id].end = first_page[id + 1];
  voices[id].offset = 0;
  voices[id].active = 1;
}

static void start_voice(uint8_t id) {
  rewind_voice(id);
  if (id < 2) {
    rewind_voice(VOICE_COUNT + id);
    if (!pcm_stream_ok) voices[VOICE_COUNT + id].offset = 16;
    fraction_error = 4;
  }
  else effects_pending = 1;
}

static void play_score(uint8_t id) {
  score_start(id);
  native_started = 1;
}

void music(uint8_t id) BANKED {
  if (pcm_native) {
    intro_ticks = 0;
    __critical { voices[LOGO_SOUND].active = 0; }
    if (music_on && (!native_started || bg_track != id)) play_score(id);
    bg_track = id;
    return;
  }
  __critical {
    intro_blocks = 0;
    voices[LOGO_SOUND].active = 0;
    if (bg_track != id || !voices[id].active) {
      voices[bg_track].active = 0;
      bg_track = id;
      if (music_on) start_voice(id);
    }
  }
}

void effect(uint8_t id) BANKED {
  if (sound_on && id >= 2 && id < VOICE_COUNT) {
    __critical { start_voice(id); }
    if (pcm_native && !(TAC_REG & 4)) start_native_effects();
  }
}

void audio_update(void) BANKED {
  if (!pcm_native) return;
  if (intro_ticks) {
    uint8_t now = (uint8_t)sys_time;
    uint16_t old = intro_ticks;
    intro_ticks += (uint8_t)(now - intro_clock);
    intro_clock = now;
    if (old < 96 && intro_ticks >= 96) effect(LOGO_SOUND);
    if (intro_ticks >= 178) {
      intro_ticks = 0;
      if (music_on) play_score(bg_track);
    }
  }
  if (music_on && native_started) score_update();
}

void audio_settings(void) BANKED {
  if (pcm_native == recorded_music) {
    __critical {
      TAC_REG = 0;
      IF_REG &= (uint8_t)~TIM_IFLAG;
      NR51_REG = NR52_REG = 0;
      memset(voices, 0, sizeof(voices));
      effects_pending = 0;
      intro_ticks = intro_blocks = 0;
      pcm_native = !recorded_music;
    }
    native_started = 0;
    if (music_on || sound_on) {
      if (pcm_native) prepare_native();
      else {
        enable_output();
        if (music_on) { __critical { start_voice(bg_track); } }
      }
    }
    last_music_on = music_on;
    return;
  }
  if (pcm_native) {
    if (!sound_on) {
      __critical {
        TAC_REG = 0;
        IF_REG &= (uint8_t)~TIM_IFLAG;
        for (uint8_t i = 2; i < VOICE_COUNT; ++i) voices[i].active = 0;
        effects_pending = 0;
      }
    }
    if (!sound_on && !music_on) {
      NR51_REG = NR52_REG = 0;
      intro_ticks = 0;
    }
    if ((sound_on || music_on) && !(NR52_REG & 0x80)) prepare_native();
    if (music_on && !native_started && !intro_ticks) play_score(bg_track);
    if (!music_on && native_started) {
      native_started = 0;
      score_reset();
      NR12_REG = NR22_REG = 0;
      if (!(TAC_REG & 4)) NR30_REG = 0;
    }
    last_music_on = music_on;
    return;
  }
  if ((music_on || sound_on) && !(NR52_REG & 0x80)) enable_output();
  __critical {
    if (!sound_on)
      for (uint8_t id = 2; id < VOICE_COUNT; ++id) voices[id].active = 0;
    if (last_music_on != music_on) {
      if (music_on && !intro_blocks) start_voice(bg_track);
      else voices[bg_track].active = 0;
      last_music_on = music_on;
    }
  }
  if (!music_on && !sound_on) {
    __critical {
      TAC_REG = 0;
      NR51_REG = NR52_REG = 0;
      IF_REG &= (uint8_t)~TIM_IFLAG;
    }
    intro_blocks = 0;
  }
}

static void read_voice(uint8_t id, int8_t *dest, uint8_t needed, uint8_t add) {
  Voice *v = &voices[id];
  const PcmPage *page = &pages[v->page];
  uint16_t next = v->offset + needed;
  if (next < page->size) {
    const int8_t *source = page->data + v->offset;
    v->offset = next;
    if (add) {
      pcm_add_src = source;
      pcm_add_dest = pcm_sum;
      pcm_add_count = mix_samples;
      pcm_add_banked(page->bank);
    } else pcm_copy_banked(dest, source, needed, page->bank);
    return;
  }
  while (needed) {
    const PcmPage *p = &pages[v->page];
    uint16_t left = p->size - v->offset;
    uint8_t n = left < needed ? (uint8_t)left : needed;
    if (add) {
      uint8_t used = (uint8_t)(dest - pcm_sum);
      uint8_t skip = (uint8_t)(-used) & (pcm_mix_step - 1);
      if (n > skip) {
        pcm_add_src = p->data + v->offset + skip;
        pcm_add_dest = dest;
        pcm_add_count = n;
        if (pcm_mix_step > 1) {
          pcm_add_dest = pcm_sum + ((used + skip) >> mix_shift);
          pcm_add_count = ((n - skip - 1) >> mix_shift) + 1;
        }
        pcm_add_banked(p->bank);
      }
    } else pcm_copy_banked(dest, p->data + v->offset, n, p->bank);
    dest += n;
    needed -= n;
    v->offset += n;
    if (v->offset == p->size) {
      v->offset = 0;
      if (++v->page == v->end) {
        if (id < 2 || id >= VOICE_COUNT) v->page = first_page[id];
        else {
          v->active = 0;
          if (!add) memset(dest, 0, needed);
          break;
        }
      }
    }
  }
}

/* Restricted wave RAM implementations reload whole wave blocks. Fold the
 * correction into that waveform without exposing an ultrasonic pulse to
 * renderers that sample the duty channel without anti-aliasing. */
static void fold_fraction(void) NAKED {
  __asm
    push bc
    ld hl,#_pcm_output
    ld a,(hl+)
    ld c,a
    ld b,(hl)
    ld a,(#_fraction_error)
    ld d,a
001$:
    ; BC addresses the coarse pair. Bit 7 selects its fine level.
    ld h,b
    ld a,c
    or #128
    ld l,a
    ld a,(hl)
    rrca
    and #0x78
    or d
    ld l,a
    inc h
    inc h
    inc h
    ld d,(hl)
    dec h
    set 7,l
    ld e,(hl)
    ld h,b
    ld l,c
    ; A correction adds at most two steps to each nibble.
    ld a,(hl)
    cp #0xe0
    jr nc,002$
    and #15
    cp #14
    jr nc,002$
    ld a,(hl)
    add e
    jr 005$
002$:
    push de
    ld a,(hl)
    and #15
    ld d,a
    ld a,e
    and #15
    add d
    cp #16
    jr c,003$
    ld a,#15
003$:
    ld d,a
    ld a,e
    and #0xf0
    ld e,a
    ld a,(hl)
    and #0xf0
    add e
    jr nc,004$
    ld a,#0xf0
004$:
    or d
    pop de
005$:
    ld (hl),a
    inc c
    ld a,c
    and #63
    jr nz,001$
    ld a,d
    ld (#_fraction_error),a
    pop bc
    ret
  __endasm;
}

void pcm_fill(void) BANKED {
  int8_t *ring = (int8_t *)((uint16_t)pcm_ring_hi << 8);
  pcm_output = ring + pcm_write_half;
  /* The logo sound starts on Flash frame 40. Menu music follows frame 74.
   * Entering a menu early skips the remaining intro immediately. */
  if (intro_blocks) {
    if (intro_blocks == 201 && sound_on) start_voice(LOGO_SOUND);
    if (++intro_blocks == 380) {
      intro_blocks = 0;
      if (music_on) start_voice(bg_track);
    }
  }
  uint8_t have_music = voices[bg_track].active;
  if (have_music) {
    read_voice(bg_track, pcm_output, PCM_BLOCK, 0);
    read_voice(VOICE_COUNT + bg_track, pcm_output + 128, PCM_BLOCK, 0);
    if (!pcm_stream_ok) fold_fraction();
  } else memset(pcm_output + 128, 8, PCM_BLOCK);
  if (have_music || effects_pending) {
    if (!pcm_native && idle_halves == 3) NR51_REG = pcm_stream_ok ? 0x55 : 0x44;
    idle_halves = 0;
  } else if (idle_halves < 3 && ++idle_halves == 3) {
    if (pcm_native) {
      TAC_REG = 0;
      NR30_REG = 0;
    } else NR51_REG = 0;
  }
  if (!effects_pending) {
    if (!have_music) memset(pcm_output, 0x88, PCM_BLOCK);
    return;
  }
  uint8_t count = have_music;
  uint8_t last_id = 0;
  for (uint8_t id = 2; id < VOICE_COUNT; ++id) {
    if (voices[id].active) { ++count; last_id = id; }
  }
  if (have_music && count == 2) {
    Voice *effect = &voices[last_id];
    const PcmPage *page = &pages[effect->page];
    uint16_t next = effect->offset + 2 * PCM_BLOCK;
    if (next < page->size) {
      /* The common music + one effect needs just one pass and one clamp. */
      pcm_add_src = page->data + effect->offset;
      effect->offset = next;
      pcm_pair_banked(page->bank);
      return;
    }
  }
  effects_pending = count != have_music;
  /* Dense mixes use fewer independent amplitudes per 128-sample block.
   * Every voice advances in original time even during simultaneous impacts. */
  static const uint8_t shifts[VOICE_COUNT + 1] = {0,0,0,0,1,2,2,2,3,3,3,3,3};
  mix_shift = shifts[count];
  pcm_mix_step = 1u << mix_shift;
  mix_samples = (uint8_t)(2 * PCM_BLOCK) >> mix_shift;
  uint8_t have_sum = 0;
  if (pcm_mix_step > 1) {
    if (have_music) pcm_begin_sparse();
    else memset(pcm_sum, 0, 2 * PCM_BLOCK);
    have_sum = 1;
  }
  for (uint8_t id = 2; id < VOICE_COUNT; ++id) {
    if (!voices[id].active) continue;
    if (!have_sum && have_music) {
      pcm_begin_sum();
      have_sum = 1;
    }
    read_voice(id, pcm_sum, 2 * PCM_BLOCK, have_sum);
    have_sum = 1;
  }
  if (pcm_mix_step > 1) pcm_finish_sparse();
  else if (have_sum) pcm_finish_sum();
  else if (!have_music) memset(pcm_output, 0x88, PCM_BLOCK);
}

void audio_init(void) BANKED {
  uint8_t *storage = (uint8_t *)actors;
  pcm_ring_hi = ((uint16_t)storage + 255u) >> 8;
  uint8_t *ring = (uint8_t *)((uint16_t)pcm_ring_hi << 8);
  pcm_sum = (int8_t *)ring + 512;
  for (uint16_t i = 0; i < 256; ++i) {
    int16_t value = (int8_t)i + 8;
    uint8_t level = value < 0 ? 0 : value > 15 ? 15 : (uint8_t)value;
    ring[256 + i] = (level << 4) | level;
  }
  for (uint8_t i = 0; i < 128; ++i) {
    uint8_t fraction = i >> 3;
    uint8_t first = (i & 7) + fraction;
    uint8_t second = (first & 7) + fraction;
    ring[640 + i] = ((first >> 3) << 4) | (second >> 3);
    ring[768 + i] = second & 7;
  }
  effects_pending = meal_vram_guard = 0;
  memset(voices, 0, sizeof(voices));
  bg_track = 0;
  last_music_on = music_on;
  intro_blocks = (music_on || sound_on) ? 1 : 0;
  pcm_native = !recorded_music;
  if (pcm_native && intro_blocks) {
    intro_blocks = 0;
    intro_clock = (uint8_t)sys_time;
    intro_ticks = 1;
    prepare_native();
  } else if (intro_blocks) enable_output();
  else {
    TAC_REG = 0;
    NR51_REG = NR52_REG = 0;
  }
}

static void prepare_native(void) {
  TAC_REG = 0;
  NR52_REG = 0;
  NR52_REG = 0x80;
  NR50_REG = 0x77;
  NR10_REG = 0;
  NR11_REG = 0x80;
  NR21_REG = 0x40;
  NR51_REG = 0x77;
  score_reset();
  native_started = 0;
  if (music_on && !intro_ticks) play_score(bg_track);
}

static void start_native_effects(void) {
  /* The two pulse voices stay connected throughout a sampled effect. */
  uint8_t *ring = (uint8_t *)((uint16_t)pcm_ring_hi << 8);
  score_fx_begin();
  NR50_REG = 0x77;
  memset(ring, 0x88, 128);
  pcm_stream_ok = pcm_cursor = pcm_phase = pcm_filling = pcm_write_half = pcm_quiet = 0;
  idle_halves = 0;
  NR30_REG = 0;
  volatile uint8_t *wave = (volatile uint8_t *)0xff30;
  for (uint8_t i = 0; i < 16; ++i) wave[i] = 0x88;
  NR30_REG = 0x80;
  NR32_REG = 0x20;
  NR33_REG = 0x80;
  pcm_start_clock();
  set_interrupts(VBL_IFLAG | TIM_IFLAG);
}

static void enable_output(void) {
  uint8_t *ring = (uint8_t *)((uint16_t)pcm_ring_hi << 8);
  memset(ring, 0x88, 128);
  memset(ring + 128, 8, 128);
  pcm_cursor = pcm_filling = pcm_write_half = pcm_phase = 0;
  pcm_quiet = 1;
  idle_halves = 3;
  TAC_REG = 0;
  NR52_REG = 0;
  NR52_REG = 0x80;
  NR51_REG = 0;
  NR50_REG = 0x77;
  /* Test this APU before selecting a driver. Some GBC-compatible
   * implementations restrict wave RAM access while CH3 is active. */
  pcm_detect_stream();
  if (!pcm_stream_ok) {
    NR21_REG = 0xc0;
    NR22_REG = 0x88;
    NR23_REG = 0;
    NR24_REG = 0x80;
    for (uint16_t limit = 65535; limit && (PCM12_REG & 0xf0) != 0x80; --limit) {}
  }
  volatile uint8_t *wave_ram = (volatile uint8_t *)0xff30;
  for (uint8_t i = 0; i < 16; ++i) wave_ram[i] = 0x88;
  NR30_REG = 0x80;
  NR32_REG = 0x20;
  NR33_REG = 0x80;
  // An ultrasonic pulse supplies eighth-step corrections between wave levels.
  NR10_REG = 0;
  NR11_REG = 0;
  NR12_REG = 8;
  NR13_REG = 255;
  NR14_REG = 0x87;
  pcm_start_clock();
  set_interrupts(VBL_IFLAG | TIM_IFLAG);
}
