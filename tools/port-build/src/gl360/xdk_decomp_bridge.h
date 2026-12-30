#pragma once
/* Phase A: minimal decomp bridge for XDK (C++03).
 * Adapted/native mirror of selected R&C1 PAL decomp symbols for boot/title flow.
 * Source of truth: out/work/rac1-decomp/src (read-only reference).
 */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mapped globals (subset). */
extern int32_t g_game_mode;
struct MenuSystemMin { int32_t state; int32_t close_request; int32_t unk10; int32_t update_count; };
extern struct MenuSystemMin menu_system_min;

/* Adapted decomp entry points. */
void decomp_enter_main_menu(void); /* game/ui/pause.c:enter_main_menu */

#ifdef __cplusplus
}
#endif
