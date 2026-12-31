#pragma once
/* Phase A: minimal decomp bridge for XDK (C++03).
 * Adapted/native mirror of selected R&C1 PAL decomp symbols for boot/title flow.
 * Source of truth: out/work/rac1-decomp/src (read-only reference).
 */
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Mapped globals (subset, from decomp pause.c/bmain.c). */
extern int32_t g_game_mode;
struct MenuPageMin { int32_t state; };
struct MenuScreenMin {
    int (*update)(void*);  /* returns action/id */
    int (*draw)(void*);
    void (*enter)(void*, int);
    void (*leave)(void*, int);
    const char* name;
};

struct MenuSystemState {
    int32_t state;
    int32_t close_request;
    int32_t unk10;
    int32_t update_count;
    int32_t unk13C;
    int32_t unk140;
    int32_t timer;
    struct MenuPageMin* current;
    struct MenuPageMin* next;
};
extern struct MenuSystemState menu_system;
extern struct MenuPageMin g_pause_menu_start_page;

struct MenuItemMin { const char* label; int id; unsigned short text_id; };
extern const MenuItemMin g_main_menu_items[];
extern int g_main_menu_item_count;
extern int g_main_menu_selected;

enum MenuPageId { MENU_PAGE_MAIN=0, MENU_PAGE_LOAD=1, MENU_PAGE_OPTIONS=2, MENU_PAGE_NEWGAME=3, MENU_PAGE_SOUND=4 };
extern int g_menu_page;
extern int g_opt_music;
extern int g_opt_sfx;
extern int g_save_detected;
extern int g_menu_action_new_game; /* latched */
extern int g_freeze_timer;
extern int g_freeze_kind; /* 0 none, 3=case3 */

void decomp_options_load(void);
void decomp_options_save(void);
void decomp_detect_save(void);

/* Input-driven menu handler (adapted from update_menu_entry_actions/page flow). */
struct MenuInput { unsigned up,down,left,right,a,b,start; };
void decomp_menu_handle_input(const MenuInput& in);

/* Adapted decomp entry points. */
void decomp_enter_main_menu(void); /* game/ui/pause.c:enter_main_menu */
void decomp_start_level(int level); /* game/system/bmain.c:start_level (state subset) */
void decomp_boot_tick_intro(int pad_pressed); /* transition.c intro path subset */
void decomp_update_menu_system(int pad_pressed); /* pause.c subset for state 0/0x2D */
void decomp_initialize_menu_preview_scene(void); /* pause.c subset (state transition) */

#ifdef __cplusplus
}
#endif
