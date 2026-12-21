#pragma bank 255
#include "meal.h"
#include "level_select_data.h"

static uint8_t previous_focus;
static uint8_t *map_entry(uint16_t pos) {
  return _SCRN0 + (pos / 20) * 32 + pos % 20;
}

static void set_entry(uint16_t pos, uint8_t tile, uint8_t attr) {
  uint8_t *p = map_entry(pos);
  VBK_REG = 1;
  set_vram_byte(p, attr);
  VBK_REG = 0;
  set_vram_byte(p, tile);
}

static void highlight(uint8_t button, uint8_t active) {
  VBK_REG = 1;
  for (uint8_t i = select_focus_starts[button]; i < select_focus_starts[button + 1]; ++i) {
    uint8_t *p = map_entry(select_focus_pos[i]);
    /* Keep the tile bank and flip bits while switching the digit ink. */
    set_vram_byte(p, (get_vram_byte(p) & 0xf8) | active);
  }
  VBK_REG = 0;
}

void picker_focus(void) BANKED {
  uint8_t next = option ? 0 : level;
  if (next == previous_focus) return;
  meal_vram_guard = 1;
  if (previous_focus != 255) highlight(previous_focus, 0);
  highlight(next, 1);
  previous_focus = next;
  meal_vram_guard = 0;
}

void picker_paint(void) BANKED {
  set_bkg_palette(0, 7, select_colors);
  VBK_REG = 0;
  /* GBDK uses a zero count for a full bank of 256 tiles. */
  set_bkg_data(0, SELECT_BANK0_COUNT, select_patterns);
#if SELECT_BANK1_COUNT > 0
  VBK_REG = 1;
  set_bkg_data(0, SELECT_BANK1_COUNT, select_patterns + 4096);
#endif
  for (uint8_t y = 0; y < 18; ++y) {
    uint8_t *dst = _SCRN0 + (uint16_t)y * 32;
    uint16_t src = (uint16_t)y * 20;
    VBK_REG = 1;
    vmemcpy(dst, (uint8_t *)select_attrs + src, 20);
    VBK_REG = 0;
    vmemcpy(dst, (uint8_t *)select_ids + src, 20);
  }
  for (uint8_t i = 0; i < select_starts[unlocked]; ++i)
    set_entry(select_pos[i], select_open_ids[i], select_open_attrs[i]);
  if (!music_on) set_entry(18, select_mute_ids[0], select_mute_attrs[0]);
  if (!sound_on) set_entry(19, select_mute_ids[1], select_mute_attrs[1]);
  previous_focus = 255;
}
