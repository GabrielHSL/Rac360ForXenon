#pragma once
// J6: minimal XDK game-host bridge (C++03).
// Goal: run original R&C1 boot/title flow (game logic) on XDK+D3D9 lane.
// This is a skeleton; real game tick/draw wiring is incremental.
#include <stdint.h>

namespace xdkgame {

struct Config {
    const char* game_root;   // e.g. "game:\\rac1\\pal"
    const char* region;      // "pal"/"ntsc"
    int boot_level;
    Config() : game_root("game:\\rac1\\pal"), region("pal"), boot_level(0) {}
};

enum BootState {
    BOOT_INIT = 0,
    BOOT_MOVIES,
    BOOT_TITLE,
    BOOT_INGAME,
    BOOT_ERROR
};

struct Status {
    bool game_logic_running;
    bool title_ready;
    int current_level;
    int boot_state; /* BootState */
    Status() : game_logic_running(false), title_ready(false), current_level(-1), boot_state(BOOT_INIT) {}
};

bool init(const Config& cfg);
void shutdown();
void tick(float dt_sec);
/* Draw current game frame via D3D9 bridge. Returns false if nothing drawn. */
bool draw(int fb_w, int fb_h);
const Status& status();

/* Host boot-state notifications from app/shell. */
void notify_movies_done();
void notify_level_loaded(int level);
void notify_title();

/* J6h: runtime bootstrap (guest mem + module/blob loading). */
bool boot_runtime();
bool load_blob_to_guest(const char* path, unsigned int guest_addr, unsigned int* out_size);

} // namespace xdkgame
