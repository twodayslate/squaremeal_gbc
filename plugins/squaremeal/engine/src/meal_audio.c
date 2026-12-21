#include "meal_voice.h"
#include <string.h>

void pcm_produce(void) NONBANKED { pcm_fill(); }

/* Use a stack-local bank save. The foreground's GB Studio bank-copy helpers
 * may be interrupted while their own shared save slot is live. */
void pcm_copy_banked(int8_t *dest, const int8_t *src, uint8_t n, uint8_t bank) NONBANKED {
  uint8_t saved = CURRENT_BANK;
  SWITCH_ROM(bank);
  memcpy(dest, src, n);
  SWITCH_ROM(saved);
}

void pcm_add_samples(void) NONBANKED;
void pcm_add_banked(uint8_t bank) NONBANKED {
  uint8_t saved = CURRENT_BANK;
  SWITCH_ROM(bank);
  pcm_add_samples();
  SWITCH_ROM(saved);
}

void pcm_mix_pair(void) NONBANKED;
void pcm_pair_banked(uint8_t bank) NONBANKED {
  uint8_t saved = CURRENT_BANK;
  SWITCH_ROM(bank);
  pcm_mix_pair();
  SWITCH_ROM(saved);
}
