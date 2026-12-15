#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "world/Terrain.h"

namespace ashwa {

/// Static scenery. The order matches World::propModelName().
enum class PropType : std::uint8_t {
    Oak, Pine, Birch, Banyan, AppleTree, Bush, Boulder, Rock, FlatRock, Reeds, LilyPad, Log,
    Windmill, Cottage, Hut, Well, Cart, Fence, StandingStone, RuinPillar, RuinArch, Temple, Watchtower,
    Tent, Campfire, PrayerFlags, Dock, Haystack, Sunflower, Signpost, Shrine, Count
};

struct Prop {
    PropType type;
    glm::vec3 position;
    float yaw = 0.0f;
    float scale = 1.0f;
};

/// Solid obstacle on the ground plane.
struct Collider {
    glm::vec2 center;
    float radius;
};

struct Landmark {
    std::string name;
    std::string blurb;
    glm::vec2 center;
    float radius;  // discovery radius
};

struct Lake {
    glm::vec2 center;
    float radius;
    float depth;
};

/// A walkable trail (people follow these).
struct Path {
    std::vector<glm::vec2> points;
};

struct WorldConfig {
    int heightResolution = 1025;  // samples per side
    float size = 2048.0f;         // metres
    int biomeResolution = 1024;
    int grassResolution = 2048;   // the edible grass map (1 m cells by default)
    std::uint64_t seed = 0xA5B3A;
    bool props = true;
};

/// The open world: terrain, water, biomes, landmarks, scenery and the edible grass.
/// Pure simulation data (no GL); the renderer uploads what it needs.
class World {
public:
    explicit World(const WorldConfig& config = {});

    const WorldConfig& config() const { return config_; }
    const Heightfield& terrain() const { return terrain_; }
    float height(glm::vec2 p) const { return terrain_.height(p); }
    glm::vec3 surface(glm::vec2 p, float lift = 0.0f) const { return {p.x, terrain_.height(p) + lift, p.y}; }
    float waterLevel() const { return 0.0f; }
    /// Water depth at p (0 on dry land).
    float waterDepth(glm::vec2 p) const { return std::max(0.0f, waterLevel() - height(p)); }
    /// Radius the player may roam within (mountains beyond).
    float playRadius() const { return config_.size * 0.5f - 110.0f; }

    // Biome channels (each 0..1): grass density, flowers, dryness, path.
    const ByteMap& grassDensity() const { return density_; }
    const ByteMap& flowers() const { return flowers_; }
    const ByteMap& dryness() const { return dryness_; }
    const ByteMap& pathMask() const { return paths_; }
    float forest(glm::vec2 p) const;

    const std::vector<Prop>& props() const { return props_; }
    const std::vector<Landmark>& landmarks() const { return landmarks_; }
    const std::vector<Lake>& lakes() const { return lakes_; }
    const std::vector<Path>& trails() const { return trails_; }
    glm::vec2 spawnPoint() const { return spawn_; }

    /// Pushes a circle of `radius` at `pos` out of every collider; returns true on contact.
    bool resolveCollision(glm::vec2& pos, float radius) const;
    bool blocked(glm::vec2 pos, float radius) const;

    // ---- edible grass --------------------------------------------------------------------
    /// Grass height in [0,1] at p (1 = full meadow, 0 = bare).
    float grass(glm::vec2 p) const { return grass_.sample(p.x, p.y); }
    const ByteMap& grassMap() const { return grass_; }
    /// Eats grass in a disc. Returns the amount eaten (in "mouthfuls", 1 = a full disc of
    /// knee-high grass of radius 0.6 m).
    float eat(glm::vec2 p, float radius, float strength);
    /// Regrows eaten grass; call at a fixed rate. Returns cells changed.
    int regrow(float dt);
    /// Changed region of the grass map since the last call (texel rect; empty if none).
    bool takeDirtyRect(glm::ivec4& rect);

    /// Name for a prop type's .glb.
    static const char* propModelName(PropType t);
    static float propRadius(PropType t);  // collision radius at scale 1 (0 = walk-through)

private:
    void generateTerrain();
    void addLandmarks();
    void buildTrails();
    void buildBiomes();
    void scatterProps();
    void placeLandmarkProps();
    void buildColliderGrid();
    void addProp(PropType t, glm::vec2 p, float yaw, float scale, bool collide = true);
    float pathDistance(glm::vec2 p) const;
    float landmarkClearance(glm::vec2 p) const;

    WorldConfig config_;
    Heightfield terrain_;
    ByteMap density_, flowers_, dryness_, paths_, forestMap_;
    ByteMap grass_;
    std::vector<std::uint8_t> grassFull_;  // regrowth target per cell
    std::vector<std::uint32_t> eatenCells_;
    float regrowAccumulator_ = 0.0f;
    glm::ivec4 dirty_{0, 0, -1, -1};

    std::vector<Prop> props_;
    std::vector<Collider> colliders_;
    std::vector<std::vector<std::uint32_t>> colliderGrid_;
    int colliderGridRes_ = 0;
    float colliderCell_ = 16.0f;
    std::vector<Landmark> landmarks_;
    std::vector<Lake> lakes_;
    std::vector<Path> trails_;
    glm::vec2 spawn_{0.0f};
};

}  // namespace ashwa
