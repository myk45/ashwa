#pragma once

#include <cstddef>

namespace ashwa {

/// One-shot sound effects.
enum class Sfx : std::size_t {
    HoofGrass, HoofDirt, HoofStone, Neigh, Whinny, Snort, Chew, Splash, Bark, Baa, Moo, FoxYip, BirdFlap, Chirp,
    Chime, Discover, Treat, Land, Click, Count
};

/// Continuous loops whose volume is driven by game state.
enum class Loop : std::size_t { Music, Wind, Crickets, Birds, Water, Count };

/// Music for the time of day.
enum class MusicStyle { Day, Night };

}  // namespace ashwa
