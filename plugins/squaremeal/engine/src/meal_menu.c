#pragma bank 255
#include "meal.h"
void menu_canvas(uint8_t painting) BANKED;
void present_menu(void) BANKED;
static uint8_t title_cursor, link_role;
static void text(uint8_t x, uint8_t y, const char *s) {
  /* The graphics bank cannot dereference a string in the menu bank. */
  char line[21];
  uint8_t n = 0;
  while (n < 20 && s[n]) { line[n] = s[n]; ++n; }
  line[n] = 0;
  menu_text(x, y, line);
}
static void count(uint8_t x, uint8_t y, uint16_t value, uint8_t digits) {
  char buf[6];
  buf[digits] = 0;
  while (digits) {
    buf[--digits] = '0' + value % 10;
    value /= 10;
  }
  text(x, y, buf);
}
static void heading(const char *s) {
  text(2, 2, s);
  text(2, 3, "----------------");
}
void show_menu(void) BANKED {
  menu_canvas(screen_mode == TITLE);
  switch (screen_mode) {
  case TITLE:
    text(1, 14, title_cursor == 0 ? "> PLAY" : "  PLAY");
    text(10, 14, title_cursor == 1 ? "> 2P LINK" : "  2P LINK");
    text(1, 16, title_cursor == 2 ? "> HELP" : "  HELP");
    text(10, 16, title_cursor == 3 ? "> SOUND" : "  SOUND");
    break;
  case PICK:
    picker_focus();
    break;
  case HELP:
    heading("HOW TO PLAY");
    text(2, 5, "D-PAD   MOVE");
    text(2, 7, "A  EAT A BLOCK");
    text(2, 8, "A  SPIT IT OUT");
    text(2, 10, "STUN A MONSTER.");
    text(2, 11, "FACE IT. PRESS A");
    text(2, 12, "TO GOBBLE IT UP!");
    text(2, 15, "A CREDITS B BACK");
    break;
  case 10:
    heading("SQUARE MEAL");
    text(3, 5, "NITROME  2007");
    text(3, 7, "ART  MAT ANNAL");
    text(3, 9, "CODE");
    text(2, 10, "HEATHER STANCLIFFE");
    text(3, 12, "MUSIC");
    text(3, 13, "LEE NICKLEN");
    text(3, 15, "B BACK");
    break;
  case LINK:
    heading("TWO-PLAYER LINK");
    text(2, 5, "CONNECT TWO GBCS");
    text(2, 6, "BY LINK CABLE.");
    text(2, 9, link_role ? "  HOST  PLAYER 1" : "> HOST  PLAYER 1");
    text(2, 11, link_role ? "> JOIN  PLAYER 2" : "  JOIN  PLAYER 2");
    text(2, 15, "A LINK    B BACK");
    break;
  case PAUSE:
    heading("GAME PAUSED");
    text(3, 6, option == 0 ? "> CONTINUE" : "  CONTINUE");
    text(3, 8, option == 1 ? "> TRY AGAIN" : "  TRY AGAIN");
    text(3, 10, option == 2 ? "> LEVEL MAP" : "  LEVEL MAP");
    text(3, 14, "START TO RESUME");
    break;
  case LOST:
    heading(link_lost ? "LINK INTERRUPTED" : "GAME OVER");
    text(3, 6, "DUNGEON");
    count(13, 6, level, 2);
    text(3, 8, "SCORE");
    count(10, 8, score, 5);
    text(3, 10, "BEST");
    count(10, 10, best, 5);
    text(2, 12, link_lost ? "A   TITLE SCREEN" : "A   TRY AGAIN");
    if (!link_lost)
      text(2, 14, "B   LEVEL MAP");
    break;
  case WON:
  case ENDING:
    heading(screen_mode == ENDING ? "DUNGEON CLEARED!" : "LEVEL COMPLETE!");
    text(3, 6, "DUNGEON");
    count(13, 6, level, 2);
    text(3, 8, "SCORE");
    count(10, 8, score, 5);
    text(3, 10, "BEST");
    count(10, 10, best, 5);
    text(2, 12, screen_mode == ENDING ? "YOU ESCAPED!" : "A   NEXT LEVEL");
    text(2, 14, screen_mode == ENDING ? "A   TITLE SCREEN" : "B   LEVEL MAP");
    break;
  default:
    heading("SOUND");
    text(3, 6, option == 0 ? "> MUSIC" : "  MUSIC");
    text(13, 6, music_on ? "ON" : "OFF");
    text(3, 9, option == 1 ? "> FX" : "  FX");
    text(13, 9, sound_on ? "ON" : "OFF");
    text(3, 12, option == 2 ? "> TRACK" : "  TRACK");
    text(11, 12, recorded_music ? "SAMPLE" : "NATIVE");
    text(2, 15, "A TOGGLE  B BACK");
    break;
  }
  present_menu();
}
static void title(void) {
  disconnect_link();
  duo = local_player = link_lost = 0;
  screen_mode = TITLE;
  option = 0;
  music(0);
  show_menu();
}
static void select_room(void) {
  screen_mode = PICK;
  option = 0;
  level = unlocked;
  room_score = 0;
  music(0);
  show_menu();
}
static void resume(void) {
  screen_mode = GAME;
  open_world();
}
void menu_input(uint8_t e) BANKED {
  if (!e)
    return;
  uint8_t ok = e & (J_A | J_START);
  switch (screen_mode) {
  case TITLE:
    if (e & (J_UP | J_DOWN))
      title_cursor ^= 2;
    else if (e & (J_LEFT | J_RIGHT))
      title_cursor ^= 1;
    else if (ok) {
      if (!title_cursor) {
        select_room();
        return;
      }
      screen_mode = title_cursor == 1 ? LINK : title_cursor == 2 ? HELP : 9;
      option = 0;
    } else
      return;
    show_menu();
    break;
  case HELP:
    if (e & J_B)
      title();
    else if (ok) {
      screen_mode = 10;
      show_menu();
    }
    break;
  case 10:
    if (ok || e & J_B) {
      screen_mode = HELP;
      show_menu();
    }
    break;
  case LINK:
    if (e & J_B) {
      title();
      return;
    }
    if (e & (J_UP | J_DOWN)) {
      link_role ^= 1;
      show_menu();
    } else if (ok) {
      text(2, 14, "WAITING... B EXIT");
      if (connect_link(link_role)) {
        duo = 1;
        local_player = link_role;
        room_score = 0;
        load_level();
      } else
        show_menu();
    }
    break;
  case PICK:
    if ((e & J_B) || (ok && option)) {
      title();
      return;
    }
    if (ok) {
      room_score = 0;
      load_level();
      return;
    }
    if (option) {
      if (!(e & J_UP)) return;
      option = 0;
    } else if ((e & J_LEFT) && level > 1)
      --level;
    else if ((e & J_RIGHT) && level < unlocked)
      ++level;
    else if ((e & J_UP) && level > 10)
      level -= 10;
    else if (e & J_DOWN) {
      if (level + 10 <= unlocked) level += 10;
      else if ((level - 1) / 10 < (unlocked - 1) / 10) level = unlocked;
      else option = 1;
    } else return;
    picker_focus();
    break;
  case PAUSE:
    if (e & (J_START | J_B)) {
      resume();
      return;
    }
    if (e & J_UP)
      option = option ? option - 1 : 2;
    else if (e & J_DOWN)
      option = (option + 1) % 3;
    else if (ok) {
      if (!option)
        resume();
      else if (option == 1)
        load_level();
      else if (duo)
        title();
      else
        select_room();
      return;
    }
    show_menu();
    break;
  case LOST:
    if (link_lost) {
      if (ok || e & J_B)
        title();
    } else if (ok)
      load_level();
    else if (e & J_B) {
      if (duo)
        title();
      else
        select_room();
    }
    break;
  case ENDING:
    if (ok)
      title();
    break;
  case WON:
    if (ok) {
      ++level;
      room_score = score;
      load_level();
    } else if (e & J_B) {
      if (duo)
        title();
      else
        select_room();
    }
    break;
  default:
    if (e & J_B) {
      title();
      return;
    }
    if (e & J_UP)
      option = option ? option - 1 : 2;
    else if (e & J_DOWN)
      option = (option + 1) % 3;
    else if (ok || e & (J_LEFT | J_RIGHT)) {
      if (option == 2)
        recorded_music ^= 1;
      else if (option == 1)
        sound_on ^= 1;
      else
        music_on ^= 1;
      audio_settings();
      save_progress();
    }
    show_menu();
    break;
  }
}
