#pragma once
// D3D9/XDK OpenRAC app shell (C++03). Incremental port/runtime integration.
#include <stdint.h>

namespace xdkapp {

struct Config {
    int width;
    int height;
    const char* level_root;   // e.g. "game:\\rac1\\pal"
    int start_level;
    Config() : width(1280), height(720), level_root("game:\\rac1\\pal"), start_level(0) {}
};

class App {
public:
    App();
    ~App();
    bool init(const Config& cfg);
    void run();
    void shutdown();
private:
    Config cfg_;
    bool running_;
    bool init_world(int level);
    void frame(float dt);
    void handle_input();
};

} // namespace xdkapp
