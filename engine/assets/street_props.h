#pragma once
// Street props the cars can knock over (smokeables): the class table 0x34026 (rows of 0x100 bytes) and the places
// 0x34027 (rows of 0x70) of TRACKB<id>.lzc. Speed.exe 1.4: loader 0x5952a0; fields after Caliko06 docs/re/props.md and
// the readers named at each field. docs/module-street-props.md.
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/collision_shape.h"
#include "core/math.h"

namespace nfsu {

struct StreetPropClass {
    std::string name;          // +0x08
    float mass = 0;            // +0x20 in tonnes (RigidBody::SetMassInertia 0x584b10)
    float inertia[3][3] = {};  // +0x30, rows of 4 floats
    float yaw_inertia = 1;     // +0x70 factor on the inertia about the upright axis (0x584b10)
    uint32_t key = 0;          // +0x80
    Vec3 centre_of_mass;       // +0xb0 in the model
    float life = 0;            // +0xc0 seconds after the hit until it vanishes, 0 = stays (0x5977f0)
    float release_limit = 0;   // +0xc4 a weaker hit does not move it (0x597980)
    float restitution = 0;     // +0xcc (0x595210)
    uint32_t surface = 0;      // +0xd4 name hash of the row in the surface table 0x6ef2d0
    uint32_t smack_type = 0;   // +0xdc name hash, one of the 17 names at 0x6ef240
    float friction = 0;        // +0xe0 (0x595220)
    uint32_t keep = 0;         // +0xe4 set: the clean-up of the pool leaves it alone (0x595750)
};

struct StreetPropPlace {
    uint32_t class_key = 0;  // +0x00
    int16_t section = 0;     // +0x04 scenery section and the index of the placement in it
    int16_t placement = 0;   // +0x06
    uint32_t model = 0;      // +0x08
    Vec3 box_min, box_max;   // +0x10, +0x20 in the world
    Mat4 world;              // +0x30

    // The two models with air drag (0x597420).
    bool has_drag() const { return model == 0x98c6023cu || model == 0x8ac70e76u; }
};

// Where the city draws a prop that does not stand as in the file.
struct StreetPropPose {
    int16_t section = 0, placement = 0;
    bool visible = true;
    Mat4 world;
};

struct StreetPropData {
    std::vector<StreetPropClass> classes;
    std::vector<StreetPropPlace> places;
    std::vector<CollisionShape> shapes;  // by the key of the class

    // First class with this key, as the search of the game (0x5962e0). nullptr without one.
    const StreetPropClass* find_class(uint32_t key) const;
    const CollisionShape* find_shape(uint32_t key) const;
};

// Empty for a track without props.
[[nodiscard]] StreetPropData load_street_props(const ChunkFile& trackb);

}  // namespace nfsu
