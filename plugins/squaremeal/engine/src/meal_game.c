#pragma bank 255
#include "meal.h"
#include <string.h>
uint8_t mw, mh, level = 1, unlocked = 1, duo, local_player, frame_count,
                screen_mode, foe_count, remaining, option, sound_on = 1,
                music_on = 1;
uint16_t score, best, room_score;
Bull bulls[2];
Foe foes[MAX_FOES];
Shot shots[MAX_SHOTS];
uint8_t hazard_clock, hidden_bulls, timer_count, spitting_players, death_frames[2];
uint8_t blast_x, blast_y, blast_ticks, finish_ticks;
typedef struct {
  uint8_t x, y, age, owner;
} Blast;
/* The largest original level has 44 bombs. This scene owns the idle VM heap. */
#define MAX_BLASTS 46
#define blasts ((Blast *)(traps + MAX_TIMERS))
static uint8_t blast_count;
static uint16_t seed, movie_phase;
static uint8_t next_dir[MAX_FOES], chosen_bull[MAX_FOES], spawn_delay;
#define SPIT_PENDING 255
#define KNOCKED 2
/* One 25 Hz movie frame per 2.389 hardware frames. */
typedef uint8_t SpikeSite[2];
#define spike_sites ((SpikeSite *)(blasts + MAX_BLASTS))
typedef char CheckRoomHeapSize[(928u + MAX_TIMERS * sizeof(Trap) +
                                    MAX_BLASTS * sizeof(Blast) +
                                    64u * sizeof(SpikeSite) <=
                                VM_HEAP_SIZE * sizeof(UWORD))
                                   ? 1
                                   : -1];
static uint8_t spike_count;
static uint8_t random_byte(void) {
  seed ^= seed << 7;
  seed ^= seed >> 9;
  seed ^= seed << 8;
  return (uint8_t)seed;
}
static uint8_t random4(void) { return random_byte() & 3; }
static uint16_t row_base[32];
static uint16_t index_of(uint8_t x, uint8_t y) {
  return y < 32 ? row_base[y] + x : (uint16_t)y * mw + x;
}
uint8_t cell(uint8_t x, uint8_t y) BANKED {
  return x >= mw || y >= mh ? 63 : room[index_of(x, y)];
}
static void put(uint8_t x, uint8_t y, uint8_t t) {
  if (x < mw && y < mh) {
    room[index_of(x, y)] = t;
    mark_cell(x, y);
  }
}
static uint8_t food(uint8_t t) {
  return (t >= 26 && t <= 28) || (t >= 48 && t <= 53);
}
static uint8_t block(uint8_t t) {
  return (t >= 1 && t <= 3) || t == 22 || t == 23;
}
static uint8_t ice(uint8_t t) { return t == 47 || (t >= 54 && t <= 56); }
static uint8_t floor_tile(uint8_t t) {
  return t == 29 || t == 45 || t == 46 || ice(t);
}
static uint8_t next_x(uint8_t x, uint8_t d) {
  return x + (d == A_R) - (d == A_L);
}
static uint8_t next_y(uint8_t y, uint8_t d) {
  return y + (d == A_D) - (d == A_U);
}
static void place(Motion *m, uint8_t x, uint8_t y) {
  m->x = m->ox = x;
  m->y = m->oy = y;
  m->elapsed = m->duration = 0;
  m->dir = A_D;
  m->px = (int16_t)x * 16;
  m->py = (int16_t)y * 12;
}
static void travel(Motion *m, uint8_t x, uint8_t y, uint8_t d, uint8_t ticks) {
  m->ox = m->x;
  m->oy = m->y;
  m->x = x;
  m->y = y;
  m->dir = d;
  m->elapsed = 0;
  m->duration = ticks;
}
/* Distances are measured in original movie pixels. A 50 by 30 square
 * occupies 16 by 12 LCD pixels. Motion advances once per movie frame. */
static const uint8_t horizontal_pixels[256] = {
  0, 0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 4, 4, 4,
  5, 5, 5, 6, 6, 6, 7, 7, 7, 8, 8, 8, 8, 9, 9, 9,
  10, 10, 10, 11, 11, 11, 12, 12, 12, 13, 13, 13, 14, 14, 14, 15,
  15, 15, 16, 16, 16, 16, 17, 17, 17, 18, 18, 18, 19, 19, 19, 20,
  20, 20, 21, 21, 21, 22, 22, 22, 23, 23, 23, 24, 24, 24, 24, 25,
  25, 25, 26, 26, 26, 27, 27, 27, 28, 28, 28, 29, 29, 29, 30, 30,
  30, 31, 31, 31, 32, 32, 32, 32, 33, 33, 33, 34, 34, 34, 35, 35,
  35, 36, 36, 36, 37, 37, 37, 38, 38, 38, 39, 39, 39, 40, 40, 40,
  40, 41, 41, 41, 42, 42, 42, 43, 43, 43, 44, 44, 44, 45, 45, 45,
  46, 46, 46, 47, 47, 47, 48, 48, 48, 48, 49, 49, 49, 50, 50, 50,
  51, 51, 51, 52, 52, 52, 53, 53, 53, 54, 54, 54, 55, 55, 55, 56,
  56, 56, 56, 57, 57, 57, 58, 58, 58, 59, 59, 59, 60, 60, 60, 61,
  61, 61, 62, 62, 62, 63, 63, 63, 64, 64, 64, 64, 65, 65, 65, 66,
  66, 66, 67, 67, 67, 68, 68, 68, 69, 69, 69, 70, 70, 70, 71, 71,
  71, 72, 72, 72, 72, 73, 73, 73, 74, 74, 74, 75, 75, 75, 76, 76,
  76, 77, 77, 77, 78, 78, 78, 79, 79, 79, 80, 80, 80, 80, 81, 81,
};
static const uint8_t vertical_pixels[256] = {
  0, 0, 0, 1, 1, 2, 2, 2, 3, 3, 4, 4, 4, 5, 5, 6,
  6, 6, 7, 7, 8, 8, 8, 9, 9, 10, 10, 10, 11, 11, 12, 12,
  12, 13, 13, 14, 14, 14, 15, 15, 16, 16, 16, 17, 17, 18, 18, 18,
  19, 19, 20, 20, 20, 21, 21, 22, 22, 22, 23, 23, 24, 24, 24, 25,
  25, 26, 26, 26, 27, 27, 28, 28, 28, 29, 29, 30, 30, 30, 31, 31,
  32, 32, 32, 33, 33, 34, 34, 34, 35, 35, 36, 36, 36, 37, 37, 38,
  38, 38, 39, 39, 40, 40, 40, 41, 41, 42, 42, 42, 43, 43, 44, 44,
  44, 45, 45, 46, 46, 46, 47, 47, 48, 48, 48, 49, 49, 50, 50, 50,
  51, 51, 52, 52, 52, 53, 53, 54, 54, 54, 55, 55, 56, 56, 56, 57,
  57, 58, 58, 58, 59, 59, 60, 60, 60, 61, 61, 62, 62, 62, 63, 63,
  64, 64, 64, 65, 65, 66, 66, 66, 67, 67, 68, 68, 68, 69, 69, 70,
  70, 70, 71, 71, 72, 72, 72, 73, 73, 74, 74, 74, 75, 75, 76, 76,
  76, 77, 77, 78, 78, 78, 79, 79, 80, 80, 80, 81, 81, 82, 82, 82,
  83, 83, 84, 84, 84, 85, 85, 86, 86, 86, 87, 87, 88, 88, 88, 89,
  89, 90, 90, 90, 91, 91, 92, 92, 92, 93, 93, 94, 94, 94, 95, 95,
  96, 96, 96, 97, 97, 98, 98, 98, 99, 99, 100, 100, 100, 101, 101, 102,
};
static void position(Motion *m) {
  uint8_t n = m->elapsed, d = m->dir;
  m->px = (int16_t)m->ox * 16;
  m->py = (int16_t)m->oy * 12;
  if (d < 2) {
    int16_t dx = horizontal_pixels[n];
    m->px += d == A_L ? -dx : dx;
  } else {
    int16_t dy = vertical_pixels[n];
    m->py += d == A_U ? -dy : dy;
  }
}
static uint8_t advance_motion(Motion *m, uint8_t speed) {
  if (!m->duration)
    return 0;
  m->elapsed += speed;
  if (m->elapsed >= m->duration) {
    uint8_t d = m->dir;
    place(m, m->x, m->y);
    m->dir = d;
    return 0;
  }
  position(m);
  return 1;
}
int16_t pixel_x(Motion *m) BANKED { return m->px; }
int16_t pixel_y(Motion *m) BANKED { return m->py; }
static const uint8_t col_forward[256] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
  5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
};
static const uint8_t col_back[256] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
  5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
};
static const uint8_t row_forward[256] = {
  0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 5, 5, 5,
  5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
  5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 6, 6, 6, 6, 6,
  6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
  6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 7, 7, 7, 7, 7, 7,
  7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
  7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 8, 8, 8, 8,
  8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
  8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9, 9,
};
static const uint8_t row_back[256] = {
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
  1, 1, 1, 1, 1, 1, 1, 1, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
  2, 2, 2, 2, 2, 2, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
  3, 3, 3, 3, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4,
  4, 4, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
  5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5, 5,
  6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6,
  6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 7, 7,
  7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
  7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 8, 8, 8, 8,
  8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8, 8,
};
static uint8_t actor_col(const Motion *m) {
  if (!m->duration || m->dir >= 2)
    return m->x;
  return m->dir == A_R ? m->ox + col_forward[m->elapsed] : m->ox - col_back[m->elapsed];
}
static uint8_t actor_row(const Motion *m) {
  if (!m->duration || m->dir < 2) return m->y;
  return m->dir == A_D ? m->oy + row_forward[m->elapsed] : m->oy - row_back[m->elapsed];
}
static uint8_t foe_at(uint8_t x, uint8_t y) {
  for (uint8_t i = 0; i < foe_count; i++)
    if (foes[i].type && actor_col(&foes[i].m) == x &&
        actor_row(&foes[i].m) == y)
      return i;
  return NOTHING;
}
static uint8_t bull_at(uint8_t x, uint8_t y) {
  for (uint8_t i = 0; i < (duo ? 2 : 1); i++)
    if (bulls[i].alive && actor_col(&bulls[i].m) == x &&
        actor_row(&bulls[i].m) == y)
      return i;
  return NOTHING;
}
static uint8_t shot_at(uint8_t x, uint8_t y) {
  for (uint8_t i = 0; i < MAX_SHOTS; i++)
    if (shots[i].type && ((shots[i].m.px + 8) >> 4) == x &&
        (shots[i].m.py + 6) / 12 == y)
      return i;
  return NOTHING;
}
static void add_score(uint8_t n) {
  if (score <= 65535u - n)
    score += n;
  hud();
}
static void remove_foe(uint8_t i) {
  if (!foes[i].type)
    return;
  foes[i].type = 0;
  --remaining;
  add_score(100);
  if (!remaining) {
    if (level < 50 && unlocked <= level) {
      unlocked = level + 1;
      save_progress();
    }
    if (bulls[0].alive || (duo && bulls[1].alive))
      finish_ticks = CHEER_DELAY + CHEER_FRAMES;
  }
}
static void kill_bull(uint8_t i) {
  Bull *b = &bulls[i];
  if (!b->alive)
    return;
  b->alive = 0;
  death_frames[i] = 10;
  b->held = 0;
  effect(DIE);
  if (!bulls[0].alive && (!duo || !bulls[1].alive))
    finish_ticks = 36;
}
static void timer_at(uint8_t x, uint8_t y, uint8_t n) {
  uint8_t free_index = timer_count;
  for (uint8_t i = 0; i < timer_count; i++) {
    if (!traps[i].ticks)
      free_index = i;
    else if (traps[i].x == x && traps[i].y == y) {
      traps[i].ticks = n;
      return;
    }
  }
  if (free_index == MAX_TIMERS)
    return;
  traps[free_index].x = x;
  traps[free_index].y = y;
  traps[free_index].ticks = n;
  if (free_index == timer_count)
    ++timer_count;
}
static void start_blast(uint8_t x, uint8_t y, uint8_t owner) {
  for (uint8_t i = 0; i < blast_count; i++)
    if (blasts[i].x == x && blasts[i].y == y && blasts[i].owner == owner)
      return;
  if (blast_count == MAX_BLASTS)
    return;
  Blast *event = &blasts[blast_count++];
  event->x = x;
  event->y = y;
  event->owner = owner;
  event->age = 0;
  blast_x = x;
  blast_y = y;
  blast_ticks = 20;
  if (owner < 2)
    hidden_bulls |= 1u << owner;
  effect(EXPLODE);
}
static void blast_neighbors(uint8_t x, uint8_t y) {
  for (int8_t dy = -1; dy <= 1; dy++)
    for (int8_t dx = -1; dx <= 1; dx++) {
      if (!dx && !dy)
        continue;
      uint8_t xx = x + dx, yy = y + dy, t = cell(xx, yy);
      if (xx >= mw || yy >= mh)
        continue;
      if (t == 23)
        start_blast(xx, yy, NOTHING);
      else if (block(t) || food(t))
        put(xx, yy, 0);
      else {
        uint8_t b = bull_at(xx, yy), f = foe_at(xx, yy);
        if (b != NOTHING)
          hidden_bulls |= 1u << b;
        else if (f != NOTHING && !foes[f].duck)
          remove_foe(f);
      }
    }
}
static void tick_blasts(void) {
  /* Reverse iteration leaves blasts started by a chain at age zero. */
  for (uint8_t n = blast_count; n; n--) {
    Blast *e = &blasts[n - 1];
    e->age++;
    if (e->age == 9)
      blast_neighbors(e->x, e->y);
    if (e->age == 20) {
      if (e->owner < 2)
        kill_bull(e->owner);
      else if (cell(e->x, e->y) == 23)
        put(e->x, e->y, 0);
      --blast_count;
      if (n - 1 != blast_count)
        *e = blasts[blast_count];
    }
  }
}
static void copy_room(void) NONBANKED {
  uint8_t old = CURRENT_BANK;
  SWITCH_ROM(BANK(meal_levels));
  const uint8_t *p = level_bytes + level_offsets[level - 1];
  mw = *p++;
  mh = *p++;
  memcpy(room, p, (uint16_t)mw * mh);
  SWITCH_ROM(old);
}
void load_level(void) BANKED {
  copy_room();
  uint16_t offset = 0;
  for (uint8_t y = 0; y < 32; ++y, offset += mw) row_base[y] = offset;
  reset_terrain_cache();
  memset(ground, 0, 464);
  memset(bulls, 0, sizeof(bulls));
  memset(foes, 0, sizeof(foes));
  memset(shots, 0, sizeof(shots));
  memset(traps, 0, MAX_TIMERS * sizeof(Trap));
  seed = 0x51ad + level;
  movie_phase = 0;
  torch_time = 0;
  blast_count = hidden_bulls = timer_count = spitting_players = 0;
  death_frames[0] = death_frames[1] = 0;
  spawn_delay = 5;
  memset(next_dir, NOTHING, sizeof(next_dir));
  spike_count = hazard_clock = 0;
  foe_count = 0;
  finish_ticks = blast_ticks = frame_count = 0;
  score = room_score;
  for (uint8_t y = 0; y < mh; y++)
    for (uint8_t x = 0; x < mw; x++) {
      uint16_t k = index_of(x, y);
      uint8_t t = room[k];
      if (t == 19 || t == 20) {
        uint8_t p = t - 19;
        place(&bulls[p].m, x, y);
        bulls[p].alive = !p || duo;
        room[k] = 0;
      } else if (t == 21 || t == 24 || t == 25 || t == 44) {
        Foe *f = &foes[foe_count++];
        f->type = t;
        place(&f->m, x, y);
        f->m.dir = random4();
        f->counter = 2 + (random4() & 1);
        chosen_bull[foe_count - 1] = duo ? random_byte() & 1 : 0;
        room[k] = 0;
      } else if (floor_tile(t)) {
        if (t == 45 && spike_count < 64) {
          spike_sites[spike_count][0] = x;
          spike_sites[spike_count++][1] = y;
        }
        ground[k] = t;
        room[k] = 0;
      }
    }
  remaining = foe_count;
  screen_mode = GAME;
  music(1);
  open_world();
}
static void knock(uint8_t i, uint8_t d) {
  Foe *f = &foes[i];
  if (f->duck || f->leap == KNOCKED)
    return;
  uint8_t back = d ^ 1, cx = actor_col(&f->m), cy = actor_row(&f->m);
  uint8_t choices[8] = {
      back, d < 2 ? A_D : A_R, d < 2 ? A_U : A_L, back, A_L, A_R, A_U, A_D};
  place(&f->m, cx, cy);
  for (uint8_t j = 0; j < 8; j++) {
    uint8_t a = choices[j], x = next_x(cx, a), y = next_y(cy, a);
    uint8_t ticks = a < 2 ? 50 : 30;
    if (j == 3) {
      x = next_x(x, a);
      y = next_y(y, a);
      ticks *= 2;
    }
    if (!cell(x, y) && foe_at(x, y) == NOTHING && bull_at(x, y) == NOTHING) {
      travel(&f->m, x, y, a, ticks);
      break;
    }
  }
  f->leap = KNOCKED;
  f->stunned = 100;
  f->charge = 0;
  effect(HIT);
}
static void park(Shot *q) {
  uint8_t t = q->type, x = q->m.x, y = q->m.y;
  q->type = 0;
  if (t == 3) {
    effect(BREAK_BOX);
    return;
  }
  effect(THUD);
  if (cell(x, y) == 0) {
    put(x, y, t);
    if (t == 23)
      timer_at(x, y, q->fuse ? q->fuse + 1 : FULL_FUSE + 1);
  }
}
/* A shot advances in original 50 x 30-pixel room coordinates. The GBC
 * renderer receives a scaled position, while flight and rebounds retain the
 * source movie's discrete speed changes and rounding at each destination. */
static void aim(Shot *q, uint8_t dir) {
  uint8_t x = next_x(q->m.x, dir), y = next_y(q->m.y, dir);
  travel(&q->m, x, y, dir, dir < 2 ? 50 : 30);
}
static void shot_step(Shot *q) {
  uint8_t d = q->m.dir, span = q->m.duration;
  uint8_t n = q->m.elapsed + q->speed;
  if (n > span)
    n = span;
  q->m.elapsed = n;
  position(&q->m);
  uint8_t crossed = d == A_L || d == A_U ? n > span / 2 : n >= span / 2;
  uint8_t x = crossed ? q->m.x : q->m.ox, y = crossed ? q->m.y : q->m.oy;
  uint8_t f = foe_at(x, y), b = bull_at(x, y);
  if (f == NOTHING) {
    uint8_t approaching = foe_at(next_x(x, d), next_y(y, d));
    if (approaching != NOTHING && foes[approaching].m.dir == (d ^ 1))
      f = approaching;
  }
  if (f != NOTHING && foes[f].leap != KNOCKED && !foes[f].duck) {
    knock(f, d);
    if (q->type == 3) {
      park(q);
      return;
    }
  }
  if (b != NOTHING) {
    kill_bull(b);
    if (q->type == 3) {
      park(q);
      return;
    }
  }
  if (n < span)
    return;
  ++q->steps;
  if (q->type == 2 && !--q->speed) {
    park(q);
    return;
  }
  x = next_x(q->m.x, d);
  y = next_y(q->m.y, d);
  uint8_t t = cell(x, y);
  f = foe_at(x, y);
  uint8_t obstruction =
      t || shot_at(x, y) != NOTHING || (f != NOTHING && foes[f].duck);
  if (q->type == 22 && q->speed == 2 && q->steps >= 3)
    obstruction = 1;
  if (!obstruction) {
    aim(q, d);
    return;
  }
  if (t == 3) {
    put(x, y, 0);
    effect(BREAK_BOX);
  }
  if (t == 23)
    timer_at(x, y, FULL_FUSE + 1);
  if ((t == 22 || q->type == 22) && q->speed > 2) {
    q->speed -= 2;
    q->steps = 0;
    d ^= 1;
    uint8_t back_x = next_x(q->m.x, d), back_y = next_y(q->m.y, d);
    if (!cell(back_x, back_y) && shot_at(back_x, back_y) == NOTHING) {
      aim(q, d);
      effect(BOUNCE);
      return;
    }
  }
  park(q);
}
static void spit(Bull *b) {
  for (uint8_t i = 0; i < MAX_SHOTS; i++) {
    Shot *q = &shots[i];
    if (q->type)
      continue;
    place(&q->m, b->m.x, b->m.y);
    q->steps = 0;
    q->type = b->held;
    q->speed = b->held == 2 ? 5 : 10;
    /* Flash transfers the displayed digit and starts the new timer with a
       50 ms callback. Two movie updates represent that callback on the GBC. */
    q->fuse = 0;
    if (b->held == 23) {
      uint8_t digit = 1 + b->fuse / 10;
      q->fuse = (digit == 10 ? FULL_FUSE : digit * 10 - 1) + 2;
    }
    aim(q, b->m.dir);
    q->m.elapsed = q->m.duration / 2;
    position(&q->m);
    b->held = 0;
    b->fuse = 0;
    effect(SPIT);
    hud();
    return;
  }
}
static void swallow(Bull *b) {
  uint8_t x = next_x(b->m.x, b->m.dir), y = next_y(b->m.y, b->m.dir);
  if (!b->target || cell(x, y) != b->target)
    return;
  put(x, y, 0);
  if (food(b->target))
    add_score(50);
  else {
    b->held = b->target;
    b->fuse = b->held == 23 ? FULL_FUSE : 0;
    hud();
  }
}
static void act(Bull *b) {
  uint8_t d = b->m.dir, x = next_x(b->m.x, d), y = next_y(b->m.y, d);
  uint8_t t = cell(x, y);
  b->target = 0;
  if (b->held) {
    if (t || shot_at(x, y) != NOTHING)
      return;
    b->target = SPIT_PENDING;
  } else if (food(t) || block(t)) {
    b->target = t;
    effect(GULP);
  } else {
    uint8_t f = foe_at(x, y);
    if (f != NOTHING && foes[f].stunned) {
      remove_foe(f);
      effect(GULP);
    }
  }
  uint8_t actor_mask = b == bulls ? 1 : 2;
  if (b->target == SPIT_PENDING)
    spitting_players |= actor_mask;
  else
    spitting_players &= ~actor_mask;
  b->act = 10;
}
static uint8_t input_dir(uint8_t k) {
  return (k & J_LEFT)    ? A_L
         : (k & J_RIGHT) ? A_R
         : (k & J_UP)    ? A_U
         : (k & J_DOWN)  ? A_D
                         : NOTHING;
}
static void player_tick(uint8_t i, uint8_t keys) {
  Bull *b = &bulls[i];
  if (!b->alive)
    return;
  if (b->held == 23 && b->fuse && b->target != SPIT_PENDING) {
    --b->fuse;
    if (!b->fuse) {
      b->held = 0;
      start_blast(actor_col(&b->m), actor_row(&b->m), i);
      return;
    }
    if (b->fuse % 10 == 9)
      hud();
  }
  if (b->act) {
    --b->act;
    if (b->target == SPIT_PENDING) {
      uint8_t release = i == 0 && b->m.dir == A_U ? 6 : 9;
      if (b->act == release) {
        spit(b);
        b->target = 0;
      }
    } else if (b->act == 1) {
      swallow(b);
      b->target = 0;
    }
    return;
  }
  if (b->stun) {
    --b->stun;
    return;
  }
  if (b->m.duration && !b->slide && input_dir(keys) == (b->m.dir ^ 1)) {
    uint8_t x = b->m.x, y = b->m.y;
    b->m.x = b->m.ox;
    b->m.y = b->m.oy;
    b->m.ox = x;
    b->m.oy = y;
    b->m.dir ^= 1;
    b->m.elapsed = b->m.duration - b->m.elapsed;
  }
  uint8_t arrived = b->m.duration;
  if (advance_motion(&b->m, 5))
    return;
  uint8_t g = ground[index_of(b->m.x, b->m.y)];
  if (arrived) {
    if (g == 29 || (g == 45 && hazard_clock < SPIKE_OPEN)) {
      kill_bull(i);
      return;
    }
    if (g == 46)
      timer_at(b->m.x, b->m.y, PRESSURE_CYCLE + 1);
    b->slide = ice(g);
    if (!b->slide)
      return;
  }
  if (!b->slide && (keys & (J_A | J_B))) {
    act(b);
    return;
  }
  uint8_t d = b->slide ? b->m.dir : input_dir(keys);
  if (d != NOTHING && d != b->m.dir) {
    b->m.dir = d;
    b->stun = 1;
    return;
  }
  if (d == NOTHING)
    return;
  uint8_t x = next_x(b->m.x, d), y = next_y(b->m.y, d), f = foe_at(x, y);
  if (duo) {
    Bull *other = &bulls[i ^ 1];
    uint8_t ox = actor_col(&other->m), oy = actor_row(&other->m);
    if (x > ox + 11 || ox > x + 11 || y > oy + 13 || oy > y + 13) {
      b->slide = 0;
      return;
    }
  }
  if (cell(x, y) || shot_at(x, y) != NOTHING || bull_at(x, y) != NOTHING ||
      (f != NOTHING && foes[f].stunned)) {
    b->slide = 0;
    return;
  }
  travel(&b->m, x, y, d, d < 2 ? 50 : 30);
  if (!b->slide)
    advance_motion(&b->m, 5);
}
/* A direction decision probes the same actors repeatedly. Cache their live
 * and reserved squares in the unused VM contexts. Refresh earlier enemies in
 * simulation order so two enemies still cannot claim a square together. */
typedef struct { uint8_t x, y; } WalkPoint;
#define walk_points ((WalkPoint *)CTXS)
typedef char WalkPointsFit[(sizeof(CTXS) >= (2 * MAX_FOES + MAX_SHOTS) * sizeof(WalkPoint)) ? 1 : -1];
static uint8_t path_enemy, cached_enemy, walk_count, probe_x, probe_y;

static void remember_foe(uint8_t i) {
  Foe *f = &foes[i];
  WalkPoint *point = walk_points + 2 * i;
  if (!f->type) { point[0].x = point[1].x = 255; return; }
  point[0].x = f->m.x;
  point[0].y = f->m.y;
  point[1].x = actor_col(&f->m);
  point[1].y = actor_row(&f->m);
}
static void prepare_walk_points(void) {
  if (cached_enemy == NOTHING) {
    for (uint8_t i = 0; i < foe_count; ++i) remember_foe(i);
    walk_count = 2 * foe_count;
    for (uint8_t i = 0; i < MAX_SHOTS; ++i) {
      Shot *q = &shots[i];
      if (q->type) {
        WalkPoint *point = walk_points + walk_count++;
        point->x = (q->m.px + 8) >> 4;
        point->y = (q->m.py + 6) / 12;
      }
    }
  } else {
    for (uint8_t i = cached_enemy; i <= path_enemy; ++i) remember_foe(i);
  }
  cached_enemy = path_enemy;
}

static uint8_t probe_open(void) NAKED {
  __asm
    ld hl,#_CTXS
    ld a,(_walk_count)
    or a
    jr z,004$
    ld b,a
    ld a,(_probe_x)
    ld d,a
    ld a,(_probe_y)
    ld e,a
001$:
    ld a,(hl+)
    cp d
    jr nz,002$
    ld a,(hl+)
    cp e
    jr z,003$
    jr 005$
002$:
    inc hl
005$:
    dec b
    jr nz,001$
004$:
    ld a,#1
    ret
003$:
    xor a
    ret
  __endasm;
}

static uint8_t can_walk(uint8_t x, uint8_t y) {
  if (x >= mw || y >= mh || room[index_of(x, y)]) return 0;
  if (cached_enemy != path_enemy) prepare_walk_points();
  probe_x = x;
  probe_y = y;
  return probe_open();
}
static uint8_t open_ahead(Foe *f, uint8_t d) {
  return can_walk(next_x(f->m.x, d), next_y(f->m.y, d));
}
static uint8_t sees_player(Foe *f) {
  uint8_t x = f->m.x, y = f->m.y, d = f->m.dir;
  for (uint8_t distance = 0; distance < 30; distance++) {
    x = next_x(x, d);
    y = next_y(y, d);
    if (bull_at(x, y) != NOTHING)
      return 1;
    if (!can_walk(x, y))
      break;
  }
  return 0;
}
static uint8_t approach(Foe *f, Bull *b) {
  uint8_t cost = 255, dir = NOTHING, bx = actor_col(&b->m),
          by = actor_row(&b->m);
  for (uint8_t d = 0; d < 4; d++) {
    uint8_t x = next_x(f->m.x, d), y = next_y(f->m.y, d);
    uint8_t n = (x > bx ? x - bx : bx - x) + (y > by ? y - by : by - y);
    if (n < cost && can_walk(x, y)) {
      cost = n;
      dir = d;
    }
  }
  return dir;
}
static uint8_t charger_direction(Foe *f, uint8_t id, Bull *b) {
  uint8_t d = f->m.dir;
  if (f->charge || sees_player(f)) {
    if (open_ahead(f, d)) {
      f->charge = 1;
      next_dir[id] = NOTHING;
      f->counter = 0;
      return d;
    }
    f->charge = 0;
  } else if (next_dir[id] != NOTHING) {
    d = next_dir[id];
    next_dir[id] = NOTHING;
    if (open_ahead(f, d))
      return d;
  } else if (f->counter) {
    --f->counter;
    if (open_ahead(f, d))
      return d;
    uint8_t a = d < 2 ? A_U : A_L;
    for (uint8_t j = 0; j < 2; j++, a ^= 1) {
      uint8_t x = next_x(f->m.x, a), y = next_y(f->m.y, a);
      if (can_walk(x, y) && can_walk(next_x(x, d), next_y(y, d))) {
        next_dir[id] = d;
        return a;
      }
    }
  }
  f->counter = 2;
  return approach(f, b);
}
static void enemy_tick(Foe *f, uint8_t id) {
  if (!f->type)
    return;
  if (f->stunned) {
    if (f->leap == KNOCKED) {
      if (!advance_motion(&f->m, 2))
        f->leap = 0;
    } else
      --f->stunned;
    return;
  }
  if (f->duck) {
    --f->duck;
    return;
  }
  if (advance_motion(&f->m, f->charge ? 4 : 2))
    return;
  f->leap = 0;
  uint8_t d = f->m.dir;
  Bull *b = &bulls[chosen_bull[id]];
  if (!b->alive)
    b = &bulls[chosen_bull[id] ^ 1];
  if (f->type == 24) {
    d = charger_direction(f, id, b);
    if (d == NOTHING)
      return;
  } else if (f->type == 44) {
    uint8_t bx = actor_col(&b->m), by = actor_row(&b->m);
    if (by != f->m.y)
      d = by < f->m.y ? A_U : A_D;
    else if (bx != f->m.x)
      d = bx < f->m.x ? A_L : A_R;
    uint8_t x = f->m.x, y = f->m.y;
    for (uint8_t n = 1; n <= 3; n++) {
      x = next_x(x, d);
      y = next_y(y, d);
      if (can_walk(x, y)) {
        f->leap = n > 1;
        travel(&f->m, x, y, d, n * (d < 2 ? 50 : 30));
        return;
      }
    }
    chosen_bull[id] = duo ? random_byte() & 1 : 0;
  } else if (f->type == 25 && !f->counter) {
    f->counter = 2 + (random4() & 1);
    f->duck = 100 + random_byte() % 50;
    return;
  }
  if (!open_ahead(f, d)) {
    uint8_t choices[4], count = 0;
    for (uint8_t j = 0; j < 4; j++)
      if (open_ahead(f, j))
        choices[count++] = j;
    if (!count)
      return;
    d = choices[random_byte() % count];
  }
  if (f->type == 25 && f->counter)
    --f->counter;
  travel(&f->m, next_x(f->m.x, d), next_y(f->m.y, d), d, d < 2 ? 50 : 30);
}
static void contacts(void) {
  for (uint8_t i = 0; i < (duo ? 2 : 1); i++) {
    Bull *b = &bulls[i];
    if (!b->alive)
      continue;
    uint8_t bx = actor_col(&b->m), by = actor_row(&b->m);
    for (uint8_t j = 0; j < foe_count; j++) {
      Foe *f = &foes[j];
      if (!f->type || f->stunned || f->leap == KNOCKED)
        continue;
      if (bx == actor_col(&f->m) && by == actor_row(&f->m)) {
        kill_bull(i);
        break;
      }
    }
  }
}
void tick_game(uint8_t p1, uint8_t p2) BANKED {
  ++frame_count;
  uint16_t previous_phase = movie_phase;
  movie_phase += 27431u;
  if (movie_phase >= previous_phase)
    return;
  if (++torch_time == 104) torch_time = 0;
  if (death_frames[0])
    --death_frames[0];
  if (death_frames[1])
    --death_frames[1];
  if (blast_ticks)
    --blast_ticks;
  if (++hazard_clock == SPIKE_CYCLE)
    hazard_clock = 0;
  if (hazard_clock == 0 || hazard_clock == SPIKE_OPEN) {
    for (uint8_t i = 0; i < spike_count; i++)
      mark_cell(spike_sites[i][0], spike_sites[i][1]);
  }
  if (finish_ticks) {
    uint8_t alive = bulls[0].alive || (duo && bulls[1].alive);
    if (!--finish_ticks) {
      screen_mode = alive && !remaining ? WON : LOST;
      if (screen_mode == WON) {
        if (score > best)
          best = score;
        save_progress();
        if (level == 50)
          screen_mode = ENDING;
      }
      option = 0;
      show_menu();
      return;
    }
    if (alive && finish_ticks == CHEER_FRAMES)
      effect(HAPPY);
    if (!alive || finish_ticks <= CHEER_FRAMES)
      return;
  }
  if (blast_count)
    tick_blasts();
  player_tick(0, p1);
  if (duo)
    player_tick(1, p2);
  for (uint8_t i = 0; i < MAX_SHOTS; i++) {
    Shot *q = &shots[i];
    if (!q->type)
      continue;
    if (q->type == 23 && q->fuse && !--q->fuse) {
      uint8_t x = (q->m.px + 8) >> 4, y = (q->m.py + 6) / 12;
      q->type = 0;
      put(x, y, 23);
      start_blast(x, y, NOTHING);
      continue;
    }
    shot_step(q);
  }
  for (uint8_t i = 0; i < timer_count; i++) {
    Trap *t = &traps[i];
    if (!t->ticks)
      continue;
    if (cell(t->x, t->y) == 23) {
      if (!--t->ticks)
        start_blast(t->x, t->y, NOTHING);
    } else if (ground[index_of(t->x, t->y)] == 46) {
      --t->ticks;
      if ((t->ticks == PRESSURE_OPEN || !t->ticks))
        mark_cell(t->x, t->y);
      if (t->ticks && t->ticks <= PRESSURE_OPEN) {
        uint8_t b = bull_at(t->x, t->y);
        if (b != NOTHING)
          kill_bull(b);
      }
    } else
      t->ticks = 0;
  }
  while (timer_count && !traps[timer_count - 1].ticks)
    --timer_count;
  {
    for (uint8_t i = 0; i < (duo ? 2 : 1); i++)
      if (bulls[i].alive) {
        uint8_t t =
            ground[index_of(actor_col(&bulls[i].m), actor_row(&bulls[i].m))];
        if (t == 29 || (t == 45 && hazard_clock < SPIKE_OPEN))
          kill_bull(i);
      }
  }
  if (spawn_delay) {
    --spawn_delay;
    return;
  }
  if ((!finish_ticks || finish_ticks > CHEER_FRAMES)) {
    cached_enemy = NOTHING;
    for (uint8_t i = 0; i < foe_count; i++) {
      path_enemy = i;
      enemy_tick(&foes[i], i);
    }
    contacts();
  }
}
