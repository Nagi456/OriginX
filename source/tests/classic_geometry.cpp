#include "client/ClassicSkinGeometry.h"
#include <cassert>
#include <string>
// The built-in classic skin models Closet hands the game when no classic skin is at hand (persona accounts). They
// must have the shape a classic account skin's geometry has (2026-11-29 logs): format_version + one
// "minecraft:geometry" array with geometry.cape, geometry.humanoid.custom and geometry.humanoid.customSlim, no
// 1.8.0 inheritance (r58-test127 sent that and the player stayed invisible).
int main()
{
    const std::string json = MyClientClassicGeometry::Json();
    assert(json.rfind("{\"format_version\":\"1.12.0\",\"minecraft:geometry\":[", 0) == 0);
    for (const char* id : {"\"identifier\":\"geometry.cape\"", "\"identifier\":\"geometry.humanoid.custom\"",
                           "\"identifier\":\"geometry.humanoid.customSlim\""})
        assert(json.find(id) != std::string::npos);
    assert(json.find("geometry.humanoid.custom:") == std::string::npos && json.find("\"bones\":[") != std::string::npos);
    assert(json.find("\"texture_width\":64,\"texture_height\":64") != std::string::npos);
    // Wide and slim arms differ only in width: the slim left arm is 3 wide.
    assert(json.find("\"size\":[3,12,4]") != std::string::npos);
    // Balanced and closed (strings hold no braces in this document).
    int depth = 0;
    for (char c : json) { if (c == '{' || c == '[') ++depth; if (c == '}' || c == ']') { assert(depth > 0); --depth; } }
    assert(depth == 0 && json.back() == '}');
    return 0;
}
