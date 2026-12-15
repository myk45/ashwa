#pragma once

#include <array>
#include <cstddef>

namespace ashwa {

/// Playable horse breeds. Models are assets/models/horse_<id>.glb (see horse.py).
struct BreedInfo {
    const char* id;
    const char* name;
    const char* origin;
    const char* description;
    float speed;    // gallop speed multiplier
    float stamina;  // stamina capacity multiplier
    float scale;    // overall size (matches the model)
    float agility;  // turning and acceleration
    float voice;    // neigh pitch (ponies are higher)
};

inline constexpr std::array<BreedInfo, 10> kBreeds{{
    {"marwari", "Marwari", "Rajasthan, India", "Proud desert horse with lyre-shaped ears that touch at the tips.", 1.02f, 1.15f, 1.0f, 1.05f, 1.0f},
    {"arabian", "Arabian", "Arabian Peninsula", "Dapple-grey, dished face, high tail. Tireless over long distances.", 1.04f, 1.3f, 0.96f, 1.1f, 1.08f},
    {"thoroughbred", "Thoroughbred", "England", "Chestnut sprinter with a white blaze. The fastest gallop.", 1.15f, 0.9f, 1.03f, 1.0f, 1.0f},
    {"mustang", "Mustang", "American West", "Hardy dun with a dark dorsal stripe and a wild, wavy mane.", 1.0f, 1.2f, 0.95f, 1.15f, 1.04f},
    {"friesian", "Friesian", "Friesland, Netherlands", "Jet black, flowing mane and feathered legs.", 0.95f, 1.0f, 1.04f, 0.95f, 0.94f},
    {"clydesdale", "Clydesdale", "Scotland", "Gentle giant with a white blaze and huge feathered hooves.", 0.85f, 1.25f, 1.14f, 0.8f, 0.86f},
    {"appaloosa", "Appaloosa", "Pacific Northwest", "A white blanket of spots over the hindquarters.", 1.0f, 1.1f, 1.0f, 1.08f, 1.0f},
    {"palomino", "Palomino", "Spain and the Americas", "Golden coat, flaxen mane and a white blaze.", 1.02f, 1.0f, 1.0f, 1.05f, 1.02f},
    {"pinto", "Pinto", "The Great Plains", "Bold brown-and-white patches, white socks.", 1.0f, 1.05f, 1.0f, 1.08f, 1.02f},
    {"shetland", "Shetland Pony", "Shetland Isles, Scotland", "Small, sturdy and fluffy, with a huge mane.", 0.72f, 1.2f, 0.66f, 1.2f, 1.35f},
}};

inline constexpr std::size_t kBreedCount = kBreeds.size();

}  // namespace ashwa
