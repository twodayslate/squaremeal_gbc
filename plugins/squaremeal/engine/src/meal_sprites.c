#pragma bank 255
#include "bankdata.h"
#include "meal.h"
#include "meal_sprite_art.h"
#include <string.h>

/* Logical strips stay attached to their entity when poses change. VRAM
 * slots are assigned separately when the next OAM frame is assembled. */
#define OBJECT_PAIRS 127
#define ENTITY_COUNT 26
typedef struct {
  uint8_t family, pose, base, detail, page;
} CachedPose;
typedef struct {
  uint8_t y, x, logical, palette, page;
} Object;
typedef struct {
  CachedPose cache[ENTITY_COUNT];
  ArtPart parts[OBJECT_PAIRS];
  /* A hardware frame selects at most 40 objects. Eighty tile pairs can
   * hold the complete displayed frame and its complete replacement. */
  struct { const uint8_t *pixels; uint8_t page; } resident[80];
  uint8_t mapped[OBJECT_PAIRS], occupied[2][80], generation, cursor, published_at, published;
  Object bodies[40], accents[40];
  uint8_t load[18], body_count, accent_count, previous_count;
  uint8_t ready[OBJECT_PAIRS], owner[80];
} DrawList;

/* Native main owns the machine. The simulation uses the VM heap and the
 * renderer uses its otherwise idle context stacks immediately above it. */
#define list ((DrawList *)(script_memory + VM_HEAP_SIZE))
typedef char
    DrawListFits[(sizeof(DrawList) <=
                  VM_MAX_CONTEXTS * VM_CONTEXT_STACK_SIZE * sizeof(UWORD))
                     ? 1
                     : -1];

static const ArtFrame *const family_frames[] = {
    art_green_player, art_blue_player, art_mud_monster, art_skull,
    art_helmet,       art_leaper,      art_objects};
static uint8_t family_bank(uint8_t family) {
  switch (family) {
  case 0: return BANK(art_green_player);
  case 1: return BANK(art_blue_player);
  case 2: return BANK(art_mud_monster);
  case 3: return BANK(art_skull);
  case 4: return BANK(art_helmet);
  case 5: return BANK(art_leaper);
  default: return BANK(art_objects);
  }
}

void reset_sprite_art(void) BANKED {
  memset(list, 0, sizeof(DrawList));
  memset(list->cache, 255, sizeof(list->cache));
}

static void load_frame(uint8_t slot, uint8_t first, uint8_t family,
                       uint8_t pose) {
  CachedPose *cached = &list->cache[slot];
  if (cached->pose == pose && cached->family == family)
    return;
  ArtFrame frame;
  uint8_t page = family_bank(family);
  MemcpyBanked(&frame, family_frames[family] + pose, sizeof(frame), page);
  uint8_t count = frame.base + frame.detail;
  ArtPart *parts = list->parts + first;
  MemcpyBanked(parts, frame.parts, count * sizeof(ArtPart), page);
  memset(list->ready + first, 0, count);
  cached->page = page;
  cached->family = family;
  cached->pose = pose;
  cached->base = frame.base;
  cached->detail = frame.detail;
}

/* Each part has a signed x/y offset, a palette and a two-byte ROM pointer.
 * The clipper works in unsigned hardware OAM coordinates after the entity
 * bounds test. This keeps its two sequential cursors in CPU registers. */
typedef char SpriteLayouts[(sizeof(ArtPart) == 5 && sizeof(Object) == 5) ? 1 : -1];
static const ArtPart *clip_parts;
static Object *clip_output;
static uint8_t clip_left, clip_top, clip_x, clip_first, clip_count, clip_room, clip_page;

static void clip_group(void) NAKED {
  __asm
    ld hl,#_clip_parts
    ld a,(hl+)
    ld d,(hl)
    ld e,a
    ld hl,#_clip_output
    ld a,(hl+)
    ld h,(hl)
    ld l,a
    ld a,(_clip_first)
    ld c,a
    ld a,(_clip_count)
    or a
    ret z
    ld b,a
001$:
    ld a,(de)
    inc de
    push hl
    ld hl,#_clip_left
    add (hl)
    pop hl
    dec a
    cp #167
    jr nc,002$
    inc a
    ld (_clip_x),a
    ld a,(de)
    inc de
    push hl
    ld hl,#_clip_top
    add (hl)
    pop hl
    dec a
    cp #143
    jr nc,003$
    inc a
    ld (hl+),a
    ld a,(_clip_x)
    ld (hl+),a
    ld a,c
    ld (hl+),a
    ld a,(de)
    ld (hl+),a
    ld a,(_clip_page)
    ld (hl+),a
    ld a,(_clip_room)
    dec a
    ld (_clip_room),a
    ret z
    jr 003$
002$:
    inc de
003$:
    inc de
    inc de
    inc de
    inc c
    dec b
    jr nz,001$
    ret
  __endasm;
}

static void collect(uint8_t slot, uint8_t first, uint8_t family, uint8_t pose,
                    int16_t x, int16_t y) {
  if (x < -24 || x >= 184 || y < -15 || y >= 164) return;
  load_frame(slot, first, family, pose);
  CachedPose *cached = &list->cache[slot];
  clip_left = (uint8_t)(x + 8);
  clip_top = (uint8_t)(y + 16);
  clip_page = cached->page;
  clip_first = first;
  clip_parts = list->parts + first;
  if (list->body_count < 40) {
    clip_count = cached->base;
    clip_room = 40 - list->body_count;
    clip_output = list->bodies + list->body_count;
    clip_group();
    list->body_count = 40 - clip_room;
  }
  if (cached->detail && list->accent_count < 40) {
    clip_parts += cached->base;
    clip_first += cached->base;
    clip_count = cached->detail;
    clip_room = 40 - list->accent_count;
    clip_output = list->accents + list->accent_count;
    clip_group();
    list->accent_count = 40 - clip_room;
  }
}
static void put_oam(volatile OAM_item_t *entry, const Object *o) {
  uint8_t logical = o->logical, v = list->mapped[logical];
  if (!list->ready[logical]) {
    const uint8_t *pixels = list->parts[logical].pixels;
    if (list->resident[v].pixels != pixels || list->resident[v].page != o->page) {
      /* Both generations can still be displayed while a frame is prepared. */
      v = list->cursor;
      while (list->occupied[0][v] || list->occupied[1][v]) {
        if (++v == 80) v = 0;
      }
      list->cursor = v == 79 ? 0 : v + 1;
      VBK_REG = v >> 6;
      meal_vram_guard = 1;
      SetBankedSpriteData((v & 63) << 1, 2, pixels, o->page);
      meal_vram_guard = 0;
      list->resident[v].pixels = pixels;
      list->resident[v].page = o->page;
      list->mapped[logical] = v;
    }
    list->ready[list->owner[v]] = 0;
    list->owner[v] = logical;
    list->ready[logical] = 1;
  }
  list->occupied[list->generation][v] = 1;
  entry->y = o->y;
  entry->x = o->x;
  entry->tile = (v & 63) << 1;
  entry->prop = o->palette | ((v >> 6) << 3);
}
static void reserve_bands(const Object *item) {
  uint8_t lo = item->y < 16 ? 0 : (item->y - 16) >> 3;
  uint8_t hi = (item->y - 1) >> 3;
  for (uint8_t band = lo; band <= hi; ++band) ++list->load[band];
}

static void flush(uint8_t scrollx, uint8_t scrolly,
                  uint8_t player_body, uint8_t player_detail) {
  /* Stage the complete shadow OAM before allowing the next VBlank DMA.
   * Keep interrupts enabled so the audio stream continues. */
  DISABLE_OAM_DMA;
  list->generation ^= 1;
  memset(list->occupied[list->generation], 0, sizeof(list->occupied[0]));
  /* The PPU takes the first ten intersecting objects on each scanline.
   * Keep the local player's face and body together in those first slots. */
  uint8_t bodies = list->body_count;
  if (bodies > 40 - player_detail) bodies = 40 - player_detail;
  Object *body = list->bodies;
  const Object *item = body;
  for (uint8_t n = bodies; n; --n) reserve_bands(item++);
  volatile OAM_item_t *entry = shadow_OAM;
  for (uint8_t i = 0; i < player_detail; ++i) {
    Object *detail = list->accents + i;
    reserve_bands(detail);
    put_oam(entry++, detail);
  }
  for (uint8_t n = player_body; n; --n) put_oam(entry++, body++);
  uint8_t used = player_detail + bodies;
  for (uint8_t i = player_detail; i < list->accent_count && used < 40; i++) {
    Object *o = &list->accents[i];
    uint8_t lo = o->y < 16 ? 0 : (o->y - 16) >> 3, hi = (o->y - 1) >> 3, b = lo;
    while (b <= hi && list->load[b] < 10)
      ++b;
    if (b <= hi)
      continue;
    for (b = lo; b <= hi; b++)
      ++list->load[b];
    put_oam(entry++, o);
    ++used;
  }
  for (uint8_t n = bodies - player_body; n; --n)
    put_oam(entry++, body++);
  for (uint8_t i = used; i < list->previous_count; i++)
    hide_sprite(i);
  list->previous_count = used;
  VBK_REG = 0;
  __critical {
    if (!(LCDC_REG & LCDCF_BG9C00)) {
      pending_x = scrollx;
      pending_y = scrolly;
      camera_pending = 1;
    }
    ENABLE_OAM_DMA;
    list->published_at = (uint8_t)sys_time;
  }
  list->published = 1;
}
static uint8_t reaction_pose(uint8_t age) {
  if (age < 2) return 0;
  if (age < 5) return 1;
  return age < 7 ? 2 : 3;
}
static uint8_t player_pose(Bull *b, uint8_t player, uint8_t step) {
  if (!b->alive)
    return 84 + reaction_pose(10 - death_frames[player]);
  if (!remaining && finish_ticks && finish_ticks <= CHEER_FRAMES)
    return 80 + reaction_pose((CHEER_FRAMES - finish_ticks) % 10);
  if (b->act) {
    uint8_t first = (spitting_players & (1u << player)) ? 60 : 40;
    return first + ((10 - b->act) >> 1) * 4 + b->m.dir;
  }
  uint8_t first = b->held ? 20 : 0;
  if (b->m.duration)
    first += 4 + step * 4;
  return first + b->m.dir;
}
void draw_meal_actors(int16_t scrollx, int16_t scrolly) BANKED {
  /* A slow draw may span a VBlank while its DMA is disabled. Keep the
   * displayed slots protected until a VBlank can commit the ready OAM. */
  if (list->published && list->published_at == (uint8_t)sys_time) return;
  list->body_count = list->accent_count = 0;
  memset(list->load, 0, sizeof(list->load));
  uint8_t step = (frame_count / 5) & 3, slow = (frame_count >> 3) & 1;
  uint8_t player_body = 0, player_detail = 0;
  for (uint8_t n = 0; n < (duo ? 2 : 1); ++n) {
    uint8_t i = local_player ^ n;
    Bull *b = &bulls[i];
    if ((!b->alive && !death_frames[i]) ||
        (b->alive && (hidden_bulls & (1u << i))))
      continue;
    collect(i, i * 12, i, player_pose(b, i, step), b->m.px + 8 - scrollx,
            b->m.py + 11 - scrolly);
    if (!player_body) {
      player_body = list->body_count;
      player_detail = list->accent_count;
    }
  }
  uint8_t i = foe_count ? (frame_count >> 3) % foe_count : 0;
  for (uint8_t k = 0; k < foe_count; k++) {
    Foe *f = &foes[i];
    if (f->type) {
      uint8_t family = f->type == 21   ? 2
                       : f->type == 24 ? 3
                       : f->type == 25 ? 4
                                       : 5;
      uint8_t pose = f->leap == 2                        ? 32 + slow * 4
                     : f->stunned                        ? 16 + slow * 4
                     : (f->duck || f->leap || f->charge) ? 24 + slow * 4
                                                         : step * 4;
      int8_t lift = f->leap && f->m.duration ? -3 : 0;
      if (family == 5 && f->leap == 1) {
        uint8_t left = f->m.duration - f->m.elapsed;
        if (left <= 20) {
          pose = left > 10 ? 40 : 44;
          lift = 0;
        } else {
          pose = f->m.elapsed < 10 ? 24 : 28;
        }
      }
      collect(2 + i, 24 + i * 7, family, pose + f->m.dir, f->m.px + 8 - scrollx,
              f->m.py + 11 - scrolly + lift);
    }
    if (++i == foe_count)
      i = 0;
  }
  for (i = 0; i < MAX_SHOTS; i++) {
    Shot *q = &shots[i];
    if (!q->type)
      continue;
    uint8_t pose = q->type == 1    ? 0
                   : q->type == 2  ? 1
                   : q->type == 3  ? 2
                   : q->type == 22 ? 3
                                   : 4;
    collect(13 + i, 101 + i * 2, 6, pose, q->m.px + 8 - scrollx,
            q->m.py + 12 - scrolly);
  }
  if (blast_ticks) {
    uint8_t phase = (20 - blast_ticks) / 3;
    collect(25, 125, 6, 5 + phase, (int16_t)blast_x * 16 + 8 - scrollx,
            (int16_t)blast_y * 12 + 12 - scrolly);
  }
  flush((uint8_t)scrollx, (uint8_t)scrolly, player_body, player_detail);
}
