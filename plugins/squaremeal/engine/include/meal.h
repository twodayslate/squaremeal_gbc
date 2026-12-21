#ifndef SQUARE_MEAL_H
#define SQUARE_MEAL_H
#include <gb/cgb.h>
#include <gb/gb.h>
#include <gbdk/platform.h>
#include <stdint.h>
#define MAX_FOES 11
#define MAX_SHOTS 12
#define MAX_TIMERS 75
#define A_L 0
#define A_R 1
#define A_U 2
#define A_D 3
#define TITLE 0
#define PICK 1
#define GAME 2
#define PAUSE 3
#define LOST 4
#define WON 5
#define HELP 6
#define LINK 7
#define ENDING 8
#define BOUNCE 2
#define GULP 3
#define BREAK_BOX 4
#define SPIT 5
#define DIE 6
#define EXPLODE 7
#define HAPPY 8
#define HIT 9
#define THUD 10
#define NOTHING 255
#define SPIKE_CYCLE 73
#define SPIKE_OPEN 30
#define PRESSURE_OPEN 25
#define PRESSURE_CYCLE 47
/* Movement keeps destination and origin so collision and presentation share one
 * timeline. */
typedef struct {
  uint8_t x, y, ox, oy, dir, elapsed, duration;
  int16_t px, py;
} Motion;
typedef struct {
  Motion m;
  uint8_t alive, held, act, stun, slide, target;
  uint16_t fuse;
} Bull;
typedef struct {
  Motion m;
  uint8_t type, stunned, duck, counter, leap, charge;
} Foe;
typedef struct {
  Motion m;
  uint8_t type, steps, speed;
  uint16_t fuse;
} Shot;
typedef struct {
  uint8_t x, y, ticks;
} Trap;
/* The dedicated native scene reuses the idle GBVM heap for its two map layers.
 */
#include "vm.h"
#define room ((uint8_t *)script_memory)
#define ground (room + 464u)
extern uint8_t mw, mh, level, unlocked, duo, local_player, frame_count,
    screen_mode, foe_count, remaining, option, sound_on, music_on;
extern uint16_t score, best, room_score;
extern Bull bulls[2];
extern Foe foes[MAX_FOES];
extern Shot shots[MAX_SHOTS];
#define traps ((Trap *)(ground + 464u))
extern uint8_t hazard_clock, hidden_bulls, timer_count;
#define FULL_FUSE 98
#define CHEER_FRAMES 35
#define CHEER_DELAY 38
extern uint8_t blast_x, blast_y, blast_ticks, link_lost, finish_ticks;

int16_t pixel_x(Motion *m) BANKED;
int16_t pixel_y(Motion *m) BANKED;
void load_level(void) BANKED;
void tick_game(uint8_t p1, uint8_t p2) BANKED;
uint8_t cell(uint8_t x, uint8_t y) BANKED;
void mark_cell(uint8_t x, uint8_t y) BANKED;
extern uint8_t spitting_players, death_frames[2];
void reset_sprite_art(void) BANKED;
void draw_meal_actors(int16_t scrollx, int16_t scrolly) BANKED;
void graphics_init(void) BANKED;
extern volatile uint8_t pending_x, pending_y, camera_pending;
extern volatile uint8_t meal_vram_guard;
void reset_terrain_cache(void) BANKED;
void open_world(void) BANKED;
extern uint8_t torch_time, torch_slot, torch_count;
extern volatile uint8_t torch_glow_index;
extern volatile uint16_t torch_next_glow;
void torch_open(void) BANKED;
void torch_draw(uint8_t left, uint8_t top) BANKED;
void torch_strip(uint8_t variant, uint8_t slice, uint8_t side, uint8_t *dest) BANKED;
void draw_world(void) BANKED;
void hud(void) BANKED;
void picker_paint(void) BANKED;
void picker_focus(void) BANKED;
void show_menu(void) BANKED;
void menu_input(uint8_t edge) BANKED;
void menu_text(uint8_t x, uint8_t y, const char *s) BANKED;
extern uint8_t recorded_music;
void audio_update(void) BANKED;
void audio_init(void) BANKED;
void music(uint8_t id) BANKED;
void effect(uint8_t id) BANKED;
void audio_settings(void) BANKED;
void save_progress(void) BANKED;
void meal_run(void) BANKED;
uint8_t connect_link(uint8_t role) BANKED;
uint8_t exchange_input(uint8_t value, uint8_t *remote) BANKED;
void disconnect_link(void) BANKED;
BANKREF_EXTERN(meal_art)

BANKREF_EXTERN(meal_title)
BANKREF_EXTERN(meal_levels)
extern const uint8_t terrain_strips[], terrain_pal[], terrain_top[],
    meal_font[], title_pixels[], title_attrib[], level_bytes[];
extern const uint16_t world_colors[], object_colors[], title_pal[],
    level_offsets[];
#endif
