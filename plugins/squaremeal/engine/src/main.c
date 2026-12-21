#include "core.h"
#include "meal.h"
/* GB Studio's reset vector references this hook. The cartridge has its own boot
 * loop. */
void core_reset_hook(void) { meal_run(); }
void main(void) { meal_run(); }
