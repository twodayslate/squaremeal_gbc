#pragma bank 255
#include "meal.h"
typedef struct {
  uint8_t x, y, split, variant;
  uint16_t slot[4]; /* top and bottom of each tile column in the scrolling map */
} TorchSite;
#include "torch_data.h"
#include <string.h>

/* One movie tick is 1/25 s. Four two-tick flame poses and a thirteen-tick
 * glow meet again after 104 ticks, including after a pause or a room reload. */
uint8_t torch_time, torch_slot, torch_count;
static const TorchSite *sites;
static uint8_t shown_time;
volatile uint8_t torch_glow_index;
volatile uint16_t torch_next_glow;

void torch_open(void) BANKED {
  uint16_t first = torch_starts[level - 1];
  sites = torch_sites + first;
  torch_count = (uint8_t)(torch_starts[level] - first);
  torch_slot = torch_slots[level - 1];
  shown_time = torch_time;
  if (torch_count && torch_slot != 8) {
    set_bkg_palette(torch_slot, 1, torch_palette);
    set_bkg_palette_entry(torch_slot, 2, torch_glow[torch_time % 13]);
  }
}

static const uint8_t *pose(uint8_t variant) {
  return torch_poses + ((uint16_t)variant << 7) + ((uint16_t)((torch_time >> 1) & 3) << 5);
}

void torch_strip(uint8_t variant, uint8_t slice, uint8_t side, uint8_t *dest) BANKED {
  const uint8_t *src;
  if (slice == 1 || slice == 2)
    src = pose(variant) + ((slice - 1) << 3);
  else
    src = torch_edges + ((uint16_t)variant << 5) + (slice == 3 ? 8 : 0);
  memcpy(dest, src + (side << 4), 8);
}

/* Signed LCD tile addressing puts tile zero at $9000 in either bank.
 * Only the sixteen-pixel-wide flame band changes. A half-tile row can
 * share the other four scanlines with a movable block or a wall cap. */
static void upload(uint16_t slot, uint8_t offset, const uint8_t *pixels, uint8_t size) {
  uint8_t *dest = (uint8_t *)0x9000 + (int16_t)(int8_t)slot * 16 + offset;
  VBK_REG = slot >> 8;
  set_data(dest, pixels, size);
}

/* Let the LCD finish a visible flame before replacing its two tile halves.
 * Use the latched camera because the next camera is published on VBlank. */
static void wait_for_flame(uint8_t world_y) {
  uint8_t first = world_y - SCY_REG;
  if (first >= 249) first = 0;
  if (first >= 128) return;
  uint8_t last = first + 7;
  uint8_t start = first < 16 ? first + (154 - 16) : first - 16;
  uint8_t line;
  if (start > last) {
    do { line = LY_REG; } while (line >= start || line <= last);
  } else {
    do { line = LY_REG; } while (line >= start && line <= last);
  }
}

void torch_draw(uint8_t left, uint8_t top) BANKED {
  if (shown_time == torch_time) return;
  uint8_t changed_pose = ((shown_time ^ torch_time) & 6);
  shown_time = torch_time;
  meal_vram_guard = 1;
  if (torch_slot != 8) {
    torch_next_glow = torch_glow[torch_time % 13];
    torch_glow_index = 0x84 | (torch_slot << 3);
  }
  if (changed_pose) {
    const TorchSite *s = sites;
    for (uint8_t i = 0; i < torch_count; ++i, ++s) {
      uint8_t x = s->x, y = s->y, split = s->split;
      if (x + 1 < left || x > left + 20 || y + split < top || y > top + 16) continue;
      const uint8_t *pixels = pose(s->variant);
      const uint16_t *slot = s->slot;
      wait_for_flame((y << 3) + (split << 2));
      for (uint8_t side = 0; side != 2; ++side, ++x, pixels += 16, slot += 2) {
        if (x < left || x > left + 20) continue;
        if (y >= top)
          upload(slot[0], split ? 8 : 0, pixels, split ? 8 : 16);
        if (split && y + 1 >= top && y + 1 <= top + 16)
          upload(slot[1], 0, pixels + 8, 8);
      }
    }
  }
  VBK_REG = 0;
  meal_vram_guard = 0;
}
