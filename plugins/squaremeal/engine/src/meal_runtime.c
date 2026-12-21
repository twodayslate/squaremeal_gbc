#pragma bank 255
#include "meal.h"
#include <stdint.h>
#define SAVE ((volatile uint8_t *)0xa000)
static void read_progress(void) {
  ENABLE_RAM;
  SWITCH_RAM(0);
  if (SAVE[0] == 'S' && SAVE[1] == 'M' && SAVE[2] == 1 && SAVE[3] >= 1 &&
      SAVE[3] <= 50 &&
      SAVE[7] == (uint8_t)(SAVE[3] ^ SAVE[4] ^ SAVE[5] ^ SAVE[6] ^ 0x5a)) {
    unlocked = SAVE[3];
    best = SAVE[4] | ((uint16_t)SAVE[5] << 8);
    sound_on = SAVE[6] & 1;
    music_on = (SAVE[6] >> 1) & 1;
    recorded_music = (SAVE[6] >> 2) & 1;
  }
  DISABLE_RAM;
}
void save_progress(void) BANKED {
  ENABLE_RAM;
  SWITCH_RAM(0);
  SAVE[0] = 0;
  SAVE[1] = 'M';
  SAVE[2] = 1;
  SAVE[3] = unlocked;
  SAVE[4] = best;
  SAVE[5] = best >> 8;
  SAVE[6] = sound_on | (music_on << 1) | (recorded_music << 2);
  SAVE[7] = SAVE[3] ^ SAVE[4] ^ SAVE[5] ^ SAVE[6] ^ 0x5a;
  SAVE[0] = 'S';
  DISABLE_RAM;
}
uint8_t link_lost;
/* Guest arms external clock before the host clocks the simultaneous input byte.
   CGB fast serial takes about 16 microseconds per byte in double speed. */
static uint8_t transfer(uint8_t role, uint8_t byte, uint8_t *in,
                        uint8_t frames) {
  uint8_t start = sys_time;
  SB_REG = byte;
  SC_REG = role ? 0x80 : 0x83;
  while (SC_REG & 0x80) {
    if ((uint8_t)(sys_time - start) >= frames) {
      SC_REG = 0;
      return 0;
    }
  }
  *in = SB_REG;
  return 1;
}
void disconnect_link(void) BANKED { SC_REG = 0; }
uint8_t connect_link(uint8_t role) BANKED {
  uint8_t in = 0, last = joypad();
  for (;;) {
    uint8_t keys = joypad();
    if ((keys & ~last) & J_B) {
      disconnect_link();
      return 0;
    }
    last = keys;
    if (transfer(role, role ? 0xb6 : 0xa5, &in, 3) &&
        in == (role ? 0xa5 : 0xb6))
      break;
    vsync();
    audio_update();
  }
  if (!role)
    vsync();
  if (!transfer(role, role ? 0x5c : unlocked, &in, 30))
    return 0;
  if (role) {
    if (in < 1 || in > 50)
      return 0;
    level = in;
  } else {
    if (in != 0x5c)
      return 0;
    level = unlocked;
  }
  return 1;
}
/* Role-specific markers distinguish fresh bytes from the previous
   shift-register contents if the other machine is still finishing a frame. */
static uint8_t linked_ticks = 1;
static uint8_t nibble(uint8_t phase, uint8_t value, uint8_t *peer) {
  uint8_t mine = (local_player ? 0x90 : 0x40) + (phase << 4),
          theirs = (local_player ? 0x40 : 0x90) + (phase << 4),
          start = sys_time, byte;
  do {
    if (transfer(local_player, mine | (value & 15), &byte, 90) &&
        (byte & 0xf0) == theirs) {
      *peer = byte & 15;
      return 1;
    }
  } while ((uint8_t)(sys_time - start) < 90);
  return 0;
}
uint8_t exchange_input(uint8_t value, uint8_t *remote) BANKED {
  uint8_t lo, hi, delta;
  if (!nibble(0, value, &lo) || !nibble(1, value >> 4, &hi) ||
      !nibble(2, linked_ticks, &delta))
    return 0;
  *remote = lo | (hi << 4);
  if (local_player)
    linked_ticks = delta;
  return 1;
}
void meal_run(void) BANKED {
  DISPLAY_OFF;
  cpu_fast();
  read_progress();
  graphics_init();
  audio_init();
  screen_mode = TITLE;
  show_menu();
  uint8_t last1 = 0, last2 = 0, previous = sys_time;
  while (1) {
    vsync();
    /* Publish the full torch color between scans, alongside the new camera. */
    if (torch_glow_index) {
      BCPS_REG = torch_glow_index;
      BCPD_REG = (uint8_t)torch_next_glow;
      BCPD_REG = torch_next_glow >> 8;
      torch_glow_index = 0;
    }
    audio_update();
    uint8_t now = sys_time, ticks = now - previous;
    if (!ticks)
      ticks = 1;
    /* Keep elapsed VBlanks across expensive scene redraws. The serial
     * packet carries the host's elapsed time as one four-bit value. */
    if (ticks > 15)
      ticks = 15;
    previous += ticks;
    uint8_t p1 = joypad(), p2 = 0, old_mode = screen_mode;
    if (duo && !link_lost) {
      uint8_t peer;
      linked_ticks = ticks;
      if (!exchange_input(p1, &peer)) {
        link_lost = 1;
        screen_mode = LOST;
        option = 0;
        show_menu();
        continue;
      }
      ticks = linked_ticks;
      if (local_player) {
        p2 = p1;
        p1 = peer;
      } else
        p2 = peer;
    }
    uint8_t e1 = p1 & ~last1, e2 = p2 & ~last2;
    last1 = p1;
    last2 = p2;
    if (screen_mode == GAME) {
      if ((e1 | e2) & J_START) {
        screen_mode = PAUSE;
        option = 0;
        show_menu();
      } else {
        for (uint8_t i = 0; i < ticks && screen_mode == GAME; i++) {
          tick_game(p1, p2);
        }
        if (screen_mode == GAME)
          draw_world();
      }
    } else
      menu_input(e1 | e2);
    if (old_mode != screen_mode)
      previous = sys_time;
  }
}
