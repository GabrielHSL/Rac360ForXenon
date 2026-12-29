#pragma once
#include <vector>
#include <string>
namespace xdklevel {
struct Placement {
    int cls;
    float matrix[16]; /* column-major 4x4 as in glTF/placements */
};
struct LevelPlacements {
    std::vector<Placement> ties;
    std::vector<Placement> shrubs;
    std::vector<Placement> mobys;
};
bool load_placements(const char* path, LevelPlacements& out);
}
