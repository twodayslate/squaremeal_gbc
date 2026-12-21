#ifndef MEAL_SPRITE_ART_H
#define MEAL_SPRITE_ART_H
#include <gbdk/platform.h>
typedef struct { int8_t x,y; uint8_t palette; const uint8_t *pixels; } ArtPart;
typedef struct { const ArtPart *parts; uint8_t base, detail; } ArtFrame;
BANKREF_EXTERN(art_green_player)
extern const ArtFrame art_green_player[];
BANKREF_EXTERN(art_blue_player)
extern const ArtFrame art_blue_player[];
BANKREF_EXTERN(art_mud_monster)
extern const ArtFrame art_mud_monster[];
BANKREF_EXTERN(art_skull)
extern const ArtFrame art_skull[];
BANKREF_EXTERN(art_helmet)
extern const ArtFrame art_helmet[];
BANKREF_EXTERN(art_leaper)
extern const ArtFrame art_leaper[];
BANKREF_EXTERN(art_objects)
extern const ArtFrame art_objects[];
#endif
