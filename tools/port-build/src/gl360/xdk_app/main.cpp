#include "app.h"
#ifdef _XBOX
#include <xtl.h>
#endif

int main() {
    xdkapp::Config cfg;
    cfg.width = 1280;
    cfg.height = 720;
    cfg.level_root = "game:\\rac1\\pal";
    cfg.start_level = 0;
    xdkapp::App app;
    if (!app.init(cfg)) return 1;
    app.run();
    app.shutdown();
    return 0;
}
