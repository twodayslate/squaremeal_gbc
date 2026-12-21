#pragma bank 255
#include "meal.h"
#include <string.h>
void title_paint(void) BANKED;

#include "bankdata.h"
#include "meal_terrain_cache.h"
#include "floor_data.h"
#include "meal_object_colors.h"
#include "terrain_data.h"
#include "torch_remap.h"
static uint8_t canvas_mode = 255;
static uint8_t cx, cy, dirty_n, dirty_x[80], dirty_y[80];
static int16_t scrollx, scrolly;
volatile uint8_t pending_x, pending_y, camera_pending;
#define MENU_LCD (LCDCF_ON | LCDCF_WIN9C00 | LCDCF_BGON)
#define WORLD_LCD (MENU_LCD | LCDCF_WINON | LCDCF_OBJ16 | LCDCF_OBJON)
#define COVER_LCD (MENU_LCD | LCDCF_BG9C00)
#define COVER_ROW 3

/* A changed room cell also affects the cap drawn above it. Once changed,
 * both strips use the live renderer until the next room load. */
static uint8_t changed_cells[58], cache_width, terrain_bank;
static const uint8_t *terrain_map;
static const uint8_t bit_mask[8] = {1, 2, 4, 8, 16, 32, 64, 128};

void reset_terrain_cache(void) BANKED {
  memset(changed_cells, 0, sizeof(changed_cells));
  cache_width = 2 * mw + 1;
  if (cache_width < 21) cache_width = 21;
  terrain_map = terrain_maps[level - 1].map;
  terrain_bank = terrain_maps[level - 1].bank;
}

static uint8_t cell_changed(uint16_t pos) {
  return changed_cells[pos >> 3] & bit_mask[pos & 7];
}

static uint8_t lookup_terrain(uint8_t tx, uint8_t ty) NONBANKED {
  uint16_t pos = (uint16_t)ty * cache_width + tx;
  uint8_t saved = CURRENT_BANK;
  SWITCH_ROM(terrain_bank);
  uint8_t id = terrain_map[pos];
  SWITCH_ROM(saved);
  return id;
}

/* A finished sprite list goes to OAM on VBlank. Latch its matching camera
 * in the same interrupt so an LCD scan never straddles two camera positions. */
static void camera_vblank(void) NONBANKED {
  if (camera_pending) {
    SCX_REG = pending_x;
    SCY_REG = pending_y;
    camera_pending = 0;
  }
}

static void write_map_tile(uint8_t x, uint8_t y, uint8_t tile, uint8_t attr) {
  uint8_t *entry = _SCRN0 + ((uint16_t)(y & 31) << 5) + (x & 31);
  meal_vram_guard = 1;
  VBK_REG = 1;
  set_vram_byte(entry, attr);
  VBK_REG = 0;
  set_vram_byte(entry, tile);
  meal_vram_guard = 0;
}

static uint8_t backing(uint8_t x, uint8_t y) {
  if (x >= mw || y >= mh)
    return 63;
  uint16_t at = (uint16_t)y * mw + x;
  uint8_t t = room[at];
  if (t)
    return t;
  t = ground[at];
  if (t == 45 && hazard_clock >= SPIKE_OPEN)
    return 60;
  if (t == 46) {
    for (uint8_t i = 0; i < timer_count; i++)
      if (traps[i].x == x && traps[i].y == y && traps[i].ticks &&
          traps[i].ticks <= PRESSURE_OPEN)
        return 61;
  }
  if (t)
    return t;
  return 57 + ((x + 3 * y) % 3);
}
/* Each eight-pixel tile combines two four-pixel strips. Twelve-pixel rows
   preserve the original foreshortening, and the next row's wall cap overlaps
   the floor. */
static void compose_tile(uint8_t tx, uint8_t ty) {
  uint8_t buf[16], pal[2], kind[2];
  uint8_t strip = ty * 2, x = tx >> 1, half = tx & 1;
  for (uint8_t j = 0; j != 2; j++, strip++) {
    uint8_t row = strip / 3, part = strip % 3, t = backing(x, row),
            slice = part + 1;
    if (part == 2) {
      uint8_t below = backing(x, row + 1);
      if (terrain_top[below]) {
        t = below;
        slice = 0;
      }
    }
    kind[j] = t;
    if (t >= 37 && t <= 43) {
      pal[j] = 8; /* Logical torch palette, assigned to a spare slot per room. */
      torch_strip(t - 37, slice, half, buf + (j << 3));
      continue;
    }
    pal[j] = terrain_pal[t];
    const uint8_t *p =
        terrain_strips + ((uint16_t)t << 6) + (slice << 4) + (half << 3);
    if (t >= 57 && t <= 59)
      p = floor_strips + ((((uint16_t)(strip & 15) * 12) + tx % 12) << 3);
    memcpy(buf + (j << 3), p, 8);
  }
  uint16_t slot = (uint16_t)(ty % 17) * 21 + (tx % 21);
  uint8_t attr = pal[0];
  if (attr == 8 || pal[1] == 8) attr = 8;
  else if (kind[0] >= 57 || (!attr && pal[1]))
    attr = pal[1];
  if (pal[0] != pal[1]) {
    uint8_t other = attr == pal[0], *row = buf + (other << 3);
    uint8_t codes = attr == 8
        ? (torch_slot == 8 ? palette_remap[(pal[other] << 3) | 5] : to_torch_palette[pal[other]])
        : palette_remap[(pal[other] << 3) | attr];
    for (uint8_t y = 0; y < 4; y++, row += 2) {
      uint8_t lo = row[0], hi = row[1], low = 0, high = 0;
      uint8_t mapping = codes;
      for (uint8_t index = 0; index < 4; index++, mapping >>= 2) {
        uint8_t mask = (index & 1 ? lo : ~lo) & (index & 2 ? hi : ~hi);
        if (mapping & 1)
          low |= mask;
        if (mapping & 2)
          high |= mask;
      }
      row[0] = low;
      row[1] = high;
    }
  }
  meal_vram_guard = 1;
  VBK_REG = slot >> 8;
  set_bkg_data((uint8_t)slot, 1, buf);
  if (attr == 8) attr = torch_slot == 8 ? 5 : torch_slot;
  write_map_tile(tx, ty, (uint8_t)slot, attr | ((slot >> 8) << 3));
}

static void world_tile(uint8_t tx, uint8_t ty) {
  uint8_t y = (uint8_t)(2 * ty) / 3, x = tx >> 1;
  uint16_t cell = (uint16_t)y * mw + x;
  if (x >= mw || y >= mh ||
      (!cell_changed(cell) && (y + 1 >= mh || !cell_changed(cell + mw)))) {
    uint8_t id = lookup_terrain(tx, ty);
    if (id) {
      /* The shared tiles flank the HUD font in VRAM bank one. */
      write_map_tile(tx, ty, id < 60 ? 100 + id : 147 + id, cached_attrs[id]);
      return;
    }
  }
  compose_tile(tx, ty);
}

static void load_font(void) {
  VBK_REG = 1;
  set_bkg_data(160, 47, meal_font);
  VBK_REG = 0;
}
static void game_colors(void) {
  set_bkg_palette(0, 8, world_colors);
  set_sprite_palette(0, 8, object_colors);
}
static uint8_t glyph(char c) {
  if (c == ' ')
    return 160;
  if (c >= 'A' && c <= 'Z')
    return 161 + c - 'A';
  if (c >= '0' && c <= '9')
    return 187 + c - '0';
  return c == '-'   ? 197
         : c == '.' ? 198
         : c == '/' ? 199
         : c == '!' ? 200
         : c == '?' ? 201
         : c == '<' ? 202
         : c == '>' ? 203
         : c == ':' ? 204
         : c == '+' ? 205
                    : 206;
}
static void print_line(uint8_t win, uint8_t x, uint8_t y, const char *s) {
  meal_vram_guard = 1;
  while (*s && x < 20) {
    uint8_t tile = glyph(*s++);
    VBK_REG = 1;
    uint8_t *entry = (win ? _SCRN1 : _SCRN0) + ((uint16_t)y << 5) + x;
    set_vram_byte(entry, win ? 143 : 15);
    VBK_REG = 0;
    set_vram_byte(entry, tile);
    x++;
  }
  meal_vram_guard = 0;
}
void menu_text(uint8_t x, uint8_t y, const char *s) BANKED {
  print_line(0, x, y, s);
}
static void number(char *p, uint16_t v, uint8_t digits) {
  while (digits) {
    --digits;
    p[digits] = (char)('0' + (v % 10));
    v /= 10;
  }
}
/* Window attributes stay fixed during a room. Write only fields that changed,
 * including when a live bomb changes its displayed countdown digit. */
static uint8_t hud_valid, hud_foes, hud_held, hud_digit;
static uint16_t hud_score;

static void hud_text(uint8_t x, uint8_t y, const char *text) {
  uint8_t tiles[20], n = 0;
  while (*text) tiles[n++] = glyph(*text++);
  meal_vram_guard = 1;
  VBK_REG = 0;
  set_win_tiles(x, y, n, 1, tiles);
  meal_vram_guard = 0;
}

void hud(void) BANKED {
  Bull *b = &bulls[local_player];
  if (!hud_valid) {
    char title[] = "L01   00000   FOE 00";
    number(title + 1, level, 2);
    number(title + 6, score, 5);
    number(title + 18, remaining, 2);
    VBK_REG = 1;
    fill_win_rect(0, 0, 20, 2, 143);
    VBK_REG = 0;
    hud_text(0, 0, title);
    hud_text(0, 1, duo ? (local_player ? "P2  " : "P1  ") : "    ");
  } else {
    if (score != hud_score) {
      char points[] = "00000";
      number(points, score, 5);
      hud_text(6, 0, points);
    }
    if (remaining != hud_foes) {
      char count[] = "00";
      number(count, remaining, 2);
      hud_text(18, 0, count);
    }
  }
  if (!hud_valid || b->held != hud_held) {
    const char *held = "EMPTY";
    switch (b->held) {
      case 1: held = "STONE"; break;
      case 2: held = "METAL"; break;
      case 3: held = "WOOD "; break;
      case 22: held = "JELLY"; break;
      case 23: held = "BOMB "; break;
    }
    hud_text(4, 1, held);
    hud_text(12, 1, b->held ? "  A SPIT" : "  A BITE");
  }
  uint8_t digit = b->held == 23 ? 1 + b->fuse / 10 : 0;
  if (!hud_valid || digit != hud_digit) {
    char seconds[] = "   ";
    if (digit) number(seconds + 1, digit, 2);
    hud_text(9, 1, seconds);
  }
  hud_score = score;
  hud_foes = remaining;
  hud_held = b->held;
  hud_digit = digit;
  hud_valid = 1;
}
static void viewpoint(void) {
  Bull *b = &bulls[local_player];
  int16_t x = b->m.px, y = b->m.py;
  if (duo && bulls[0].alive && bulls[1].alive) {
    x = (bulls[0].m.px + bulls[1].m.px) / 2;
    y = (bulls[0].m.py + bulls[1].m.py) / 2;
    /* The LCD shows fewer squares. Keep the local player on its edge
     * when the reference camera midpoint would put that player offscreen. */
    if (x < b->m.px - 72)
      x = b->m.px - 72;
    if (x > b->m.px + 72)
      x = b->m.px + 72;
    if (y < b->m.py - 54)
      y = b->m.py - 54;
    if (y > b->m.py + 54)
      y = b->m.py + 54;
  } else if (duo && !b->alive) {
    x = bulls[local_player ^ 1].m.px;
    y = bulls[local_player ^ 1].m.py;
  }
  int16_t sx = x - 72, sy = y - 57, maxx = (int16_t)mw * 16 - 160,
          maxy = (int16_t)mh * 12 - 128;
  if (sx < 0)
    sx = 0;
  if (sy < 0)
    sy = 0;
  if (sx > maxx)
    sx = maxx;
  if (sy > maxy)
    sy = maxy;
  scrollx = sx < 0 ? 0 : sx;
  scrolly = sy < 0 ? 0 : sy;
}
void mark_cell(uint8_t x, uint8_t y) BANKED {
  /* Newly exposed strips are drawn from the map when the camera moves. */
  uint16_t cell = (uint16_t)y * mw + x;
  changed_cells[cell >> 3] |= bit_mask[cell & 7];
  uint8_t tx = x * 2, ty = (uint16_t)y * 12 / 8;
  if (tx + 1 < cx || tx > cx + 20 || ty + 1 < cy || ty > cy + 17)
    return;
  for (uint8_t i = 0; i < dirty_n; i++)
    if (dirty_x[i] == x && dirty_y[i] == y)
      return;
  if (dirty_n < 80) {
    dirty_x[dirty_n] = x;
    dirty_y[dirty_n++] = y;
  }
}
void draw_world(void) BANKED {
  viewpoint();
  uint8_t nx = scrollx >> 3, ny = scrolly >> 3;
  if (nx != cx || ny != cy) {
    /* Redraw only the difference of the two viewports, including diagonals
     * and multi-tile moves after a long tick or a co-op camera change. */
    for (uint8_t y = ny; y <= ny + 16; ++y) {
      uint8_t first = nx, end = nx + 21;
      if (y >= cy && y <= cy + 16) {
        if (nx == cx) continue;
        if (nx > cx && first < cx + 21) first = cx + 21;
        if (nx < cx && end > cx) end = cx;
      }
      for (uint8_t x = first; x < end; ++x) world_tile(x, y);
    }
  }
  cx = nx;
  cy = ny;
  for (uint8_t i = 0; i < dirty_n; i++) {
    uint8_t x = dirty_x[i] * 2;
    int16_t y0 = (int16_t)dirty_y[i] * 12 - 4;
    if (y0 < 0)
      y0 = 0;
    uint8_t ya = y0 >> 3, yb = (dirty_y[i] * 12u + 11) >> 3;
    for (uint8_t y = ya; y <= yb; y++)
      for (uint8_t j = 0; j < 2; j++)
        if (x + j >= cx && x + j <= cx + 20 && y >= cy && y <= cy + 16)
          world_tile(x + j, y);
  }
  dirty_n = 0;
  if (torch_count) torch_draw(cx, cy);
  draw_meal_actors(scrollx, scrolly);
}
void graphics_init(void) BANKED {
  LCDC_REG = 0x43;
  SPRITES_8x16;
  game_colors();
  load_font();
  /* The window uses just the first two rows of the upper tile map for the
   * HUD. Reserve a separate 20x18 view below it for scene changes. Palette
   * seven and the font are shared by every menu and dungeon. */
  uint8_t *cover = _SCRN1 + COVER_ROW * 32;
  VBK_REG = 1;
  vmemset(cover, 15, 18 * 32);
  VBK_REG = 0;
  vmemset(cover, glyph(' '), 18 * 32);
  const char *label = "LOADING";
  for (uint8_t i = 0; label[i]; ++i)
    set_vram_byte(cover + 8 * 32 + 6 + i, glyph(label[i]));
  __critical { add_VBL(camera_vblank); }
}

/* While the upper map is on screen, the renderer builds the next scene
 * into the lower map. Every map switch happens between displayed frames. */
static void cover_scene(void) {
  if (LCDC_REG & LCDCF_ON) vsync();
  camera_pending = torch_glow_index = 0;
  move_bkg(0, COVER_ROW * 8);
  LCDC_REG = COVER_LCD;
}

void present_menu(void) BANKED {
  if (!(LCDC_REG & LCDCF_BG9C00)) return;
  vsync();
  move_bkg(0, 0);
  LCDC_REG = MENU_LCD;
}

void open_world(void) BANKED {
  canvas_mode = 255;
  cover_scene();
  meal_vram_guard = 1;
  game_colors();
  torch_open();
  load_font();
  VBK_REG = 1;
  SetBankedBkgData(101, 59, cached_pixels, BANK(meal_terrain_cache));
  SetBankedBkgData(207, 49, cached_pixels + 59 * 16, BANK(meal_terrain_cache));
  VBK_REG = 0;
  viewpoint();
  cx = scrollx >> 3;
  cy = scrolly >> 3;
  for (uint8_t y = cy; y <= cy + 16; y++)
    for (uint8_t x = cx; x <= cx + 20; x++)
      world_tile(x, y);
  dirty_n = 0;
  reset_sprite_art();
  for (uint8_t i = 0; i < 40; i++)
    hide_sprite(i);
  move_win(7, 128);
  hud_valid = 0;
  meal_vram_guard = 1;
  hud();
  draw_meal_actors(scrollx, scrolly);
  vsync();
  move_bkg(scrollx, scrolly);
  LCDC_REG = WORLD_LCD;
}

/* The LCD may be displaying the upper map, so use explicit destinations
 * for the menu background rather than the active background map register. */
static void menu_rect(uint8_t x, uint8_t y, uint8_t w, uint8_t h, uint8_t tile) {
  uint8_t *row = _SCRN0 + ((uint16_t)y << 5) + x;
  for (; h; --h, row += 32) vmemset(row, tile, w);
}
static const uint8_t bevel[16] = {0,   255, 126, 129, 190, 65,  190, 65,
                                  190, 65,  190, 65,  126, 129, 0,   0};
void menu_canvas(uint8_t painting) BANKED {
  if (canvas_mode == screen_mode)
    return;
  canvas_mode = screen_mode;
  cover_scene();
  meal_vram_guard = 1;
  move_win(7, 144);
  for (uint8_t i = 0; i < 40; i++)
    hide_sprite(i);
  if (screen_mode == PICK) {
    picker_paint();
    meal_vram_guard = 0;
    return;
  }
  game_colors();
  load_font();
  VBK_REG = 1;
  menu_rect(0, 0, 20, 18, 15);
  VBK_REG = 0;
  menu_rect(0, 0, 20, 18, 160);
  title_paint();
  if (!painting) {
    VBK_REG = 1;
    set_bkg_data(208, 1, bevel);
    menu_rect(1, 1, 18, 16, 15);
    VBK_REG = 0;
    menu_rect(1, 1, 18, 16, 160);
    menu_rect(1, 1, 18, 1, 208);
    menu_rect(1, 16, 18, 1, 208);
    menu_rect(1, 1, 1, 16, 208);
    menu_rect(18, 1, 1, 16, 208);
  }
  meal_vram_guard = 0;
}
