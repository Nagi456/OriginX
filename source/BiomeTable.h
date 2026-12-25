#pragma once
// Map stage 3 (biomes): the game's biome names (Biome::mHash, the same text the Debug Menu shows) to a fixed number
// that fits the map's one byte per cell, with an English name and a colour for the world map's Biomes view.
// Numbers are this table's order + 1 and are saved in map files: only ever append. 0 = not read, 255 = a name not
// in the table (the DLL logs it once).
#include <cstdint>
#include <iterator>
#include <string>
#include <string_view>
namespace MyClientMap {
struct BiomeInfo {const char* id;const wchar_t* name;uint32_t rgb;};
inline constexpr BiomeInfo kBiomes[]={
 {"plains",L"Plains",0x8db360},{"sunflower_plains",L"Sunflower Plains",0xb5db88},{"forest",L"Forest",0x056621},
 {"flower_forest",L"Flower Forest",0x2d8e49},{"forest_hills",L"Forest Hills",0x22551c},{"birch_forest",L"Birch Forest",0x307444},
 {"birch_forest_hills",L"Birch Forest Hills",0x1f5f32},{"birch_forest_mutated",L"Old Growth Birch Forest",0x589c6c},
 {"birch_forest_hills_mutated",L"Old Growth Birch Hills",0x47875a},{"roofed_forest",L"Dark Forest",0x40511a},
 {"roofed_forest_mutated",L"Dark Forest Hills",0x687942},{"taiga",L"Taiga",0x0b6659},{"taiga_hills",L"Taiga Hills",0x163933},
 {"taiga_mutated",L"Taiga Mountains",0x338e81},{"mega_taiga",L"Old Growth Pine Taiga",0x596651},
 {"mega_taiga_hills",L"Old Growth Pine Hills",0x454f3e},{"redwood_taiga_mutated",L"Old Growth Spruce Taiga",0x818e79},
 {"redwood_taiga_hills_mutated",L"Old Growth Spruce Hills",0x6d7766},{"cold_taiga",L"Snowy Taiga",0x31554a},
 {"cold_taiga_hills",L"Snowy Taiga Hills",0x243f36},{"cold_taiga_mutated",L"Snowy Taiga Mountains",0x597d72},
 {"ice_plains",L"Snowy Plains",0xd0e8f0},{"ice_plains_spikes",L"Ice Spikes",0xb4dcdc},{"ice_mountains",L"Snowy Mountains",0xa0a0a0},
 {"desert",L"Desert",0xfa9418},{"desert_hills",L"Desert Hills",0xd25f12},{"desert_mutated",L"Desert Lakes",0xffbc40},
 {"savanna",L"Savanna",0xbdb25f},{"savanna_plateau",L"Savanna Plateau",0xa79d64},{"savanna_mutated",L"Windswept Savanna",0xe5da87},
 {"savanna_plateau_mutated",L"Shattered Savanna Plateau",0xcfc58c},{"mesa",L"Badlands",0xd94515},
 {"mesa_plateau",L"Badlands Plateau",0xca8c65},{"mesa_plateau_stone",L"Wooded Badlands",0xb09765},{"mesa_bryce",L"Eroded Badlands",0xff6d3d},
 {"mesa_plateau_mutated",L"Modified Badlands Plateau",0xf2b48d},{"mesa_plateau_stone_mutated",L"Modified Wooded Badlands",0xd8bf8d},
 {"jungle",L"Jungle",0x537b09},{"jungle_hills",L"Jungle Hills",0x2c4205},{"jungle_edge",L"Sparse Jungle",0x628b17},
 {"jungle_mutated",L"Modified Jungle",0x7ba331},{"jungle_edge_mutated",L"Modified Jungle Edge",0x8ab33f},
 {"bamboo_jungle",L"Bamboo Jungle",0x768e14},{"bamboo_jungle_hills",L"Bamboo Jungle Hills",0x3b470a},
 {"swampland",L"Swamp",0x07f9b2},{"swampland_mutated",L"Swamp Hills",0x2fffda},{"mangrove_swamp",L"Mangrove Swamp",0x67352b},
 {"river",L"River",0x0000ff},{"frozen_river",L"Frozen River",0xa0a0ff},{"beach",L"Beach",0xfade55},{"stone_beach",L"Stony Shore",0xa2a284},
 {"cold_beach",L"Snowy Beach",0xfaf0c0},{"ocean",L"Ocean",0x000070},{"deep_ocean",L"Deep Ocean",0x000030},
 {"warm_ocean",L"Warm Ocean",0x0000ac},{"deep_warm_ocean",L"Deep Warm Ocean",0x000050},{"lukewarm_ocean",L"Lukewarm Ocean",0x000090},
 {"deep_lukewarm_ocean",L"Deep Lukewarm Ocean",0x000040},{"cold_ocean",L"Cold Ocean",0x202070},{"deep_cold_ocean",L"Deep Cold Ocean",0x202038},
 {"frozen_ocean",L"Frozen Ocean",0x7070d6},{"deep_frozen_ocean",L"Deep Frozen Ocean",0x404090},{"mushroom_island",L"Mushroom Fields",0xff00ff},
 {"mushroom_island_shore",L"Mushroom Field Shore",0xa000ff},{"extreme_hills",L"Windswept Hills",0x606060},
 {"extreme_hills_mutated",L"Windswept Gravelly Hills",0x888888},{"extreme_hills_edge",L"Mountain Edge",0x72789a},
 {"extreme_hills_plus_trees",L"Windswept Forest",0x507050},{"extreme_hills_plus_trees_mutated",L"Gravelly Mountains+",0x789878},
 {"meadow",L"Meadow",0x83bb6d},{"grove",L"Grove",0x8ab2a6},{"snowy_slopes",L"Snowy Slopes",0xc4c4c4},{"jagged_peaks",L"Jagged Peaks",0xdcdcc8},
 {"frozen_peaks",L"Frozen Peaks",0xb0b3ce},{"stony_peaks",L"Stony Peaks",0x7b8f74},{"cherry_grove",L"Cherry Grove",0xff91c8},
 {"pale_garden",L"Pale Garden",0x9a9a8c},{"lush_caves",L"Lush Caves",0x5ac85a},{"dripstone_caves",L"Dripstone Caves",0x8c6a50},
 {"deep_dark",L"Deep Dark",0x0f2a33},{"hell",L"Nether Wastes",0xbf3b3b},{"crimson_forest",L"Crimson Forest",0xdd0808},
 {"warped_forest",L"Warped Forest",0x49907b},{"soul_sand_valley",L"Soul Sand Valley",0x5e3830},{"basalt_deltas",L"Basalt Deltas",0x403636},
 {"the_end",L"The End",0x8080ff},{"legacy_frozen_ocean",L"Legacy Frozen Ocean",0x9090a0},
 // The game's own name for the soul sand valley, and biomes of 26.70 (2026-12-25).
 {"soulsand_valley",L"Soul Sand Valley",0x5e3830},{"dappled_forest",L"Dappled Forest",0xc08a3e},{"ice_caves",L"Ice Caves",0x9cc4e8},
 {"sulfur_caves",L"Sulfur Caves",0xc8b84a},
};
constexpr uint8_t BiomeUnknown=255;
inline uint8_t BiomeIndex(std::string_view id){
 if(id.substr(0,10)=="minecraft:")id.remove_prefix(10);
 for(size_t i=0;i<std::size(kBiomes);++i)if(id==kBiomes[i].id)return uint8_t(i+1);
 return BiomeUnknown;
}
inline const BiomeInfo* BiomeAt(uint8_t n){return n>=1 && n<=std::size(kBiomes)?&kBiomes[n-1]:nullptr;}
inline std::wstring BiomeName(uint8_t n){if(n==BiomeUnknown)return L"Unknown biome";auto* b=BiomeAt(n);return b?b->name:L"";}
// How a biome colours grass, leaves, leaf litter and water (the game's own values, tools/make_map_tables.py).
struct BiomeLook {uint32_t grass,leaves,dryLeaves,water;};
inline constexpr BiomeLook kBiomeLook[]={
#include "BiomeLook.inc"
};
static_assert(std::size(kBiomeLook)==std::size(kBiomes));
inline const BiomeLook& BiomeLookAt(uint8_t n){return kBiomeLook[n>=1 && n<=std::size(kBiomeLook)?n-1:0];}   // not read: as plains
inline uint32_t BiomeColor(uint8_t n){if(n==BiomeUnknown)return 0x505050;auto* b=BiomeAt(n);return b?b->rgb:0;}
}
