#pragma once
// A street prop as a rigid body (smokeable). Speed.exe 1.4: step 0x597420, rest rules 0x597fa0/0x597ea0/0x597b80, hit
// 0x597980. docs/module-street-props.md.
#include <utility>
#include <vector>

#include "assets/street_props.h"
#include "physics/convex_hull.h"
#include "physics/rigid_body.h"
#include "physics/track_collision.h"

namespace nfsu {

enum class PropState {
    Standing,  // not hit yet, no physics
    Loose,     // falls or flies
    Resting,   // lies still until the next hit
};

class PropBody {
public:
    // shape: nullptr takes the box of the game. world may scale the model.
    PropBody(const StreetPropClass& type, const CollisionShape* shape, const Mat4& world, const GroundSource& ground);

    void step(float dt, const TrackCollision& collision);

    PropState state() const { return state_; }
    // Holds like a post: standing, and only an impulse of this size breaks it off.
    bool fixed() const { return state_ == PropState::Standing && release_limit_ > 0; }
    float release_limit() const { return release_limit_; }
    // Breaks off with the part of the impulse it takes, at its foot (0x597980).
    void release(Vec3 impulse);

    // Impulse at r from the centre of mass. The prop comes loose.
    void apply_impulse(Vec3 r, Vec3 impulse);
    float inv_mass() const { return inv_mass_; }
    float impulse_term(Vec3 r, Vec3 n) const;  // 1/m + n·((I⁻¹(r×n))×r)
    Vec3 velocity_at(Vec3 r) const { return velocity_ + cross(omega_, r); }
    rigid::ContactMaterial material() const { return material_; }
    uint32_t surface() const { return surface_; }  // StreetPropClass::surface
    bool at_wall() const { return at_wall_; }      // touched a wall in the last step (counter +0x130, 0x465640)

    Vec3 position() const { return position_; }  // centre of mass
    void set_position(Vec3 p) { position_ = p; }
    Vec3 velocity() const { return velocity_; }
    Vec3 axis(int k) const { return axis_[k]; }
    const ConvexHull& hull() const { return hull_; }  // from the centre of mass, along the axes
    const std::vector<std::pair<Vec3, Vec3>>& edge_lines() const { return edge_lines_; }

    Mat4 world_matrix() const;
    double seconds_since_hit() const { return since_hit_; }
    double seconds_at_rest() const { return at_rest_; }
    bool lost() const { return lost_; }  // fell out of the world

private:
    void raise_out_of(const GroundSource& ground);
    void substep(float h);
    void refresh();  // velocity and spin from the momenta
    Vec3 to_world(Vec3 v) const { return axis_[0] * v.x + axis_[1] * v.y + axis_[2] * v.z; }
    Vec3 spin_from(Vec3 angular_momentum) const;
    void touch_ground();
    void touch_wall(Vec3 before, const TrackCollision& collision);
    void settle();

    ConvexHull hull_;
    std::vector<std::pair<Vec3, Vec3>> edge_lines_;
    Vec3 origin_;  // of the model, from the centre of mass, along the axes
    Vec3 scale_{1, 1, 1};
    float mass_ = 0, inv_mass_ = 0;
    float inv_inertia_[3][3] = {};
    rigid::ContactMaterial material_;
    float release_limit_ = 0;
    uint32_t surface_ = 0;

    PropState state_ = PropState::Standing;
    Vec3 position_, axis_[3], momentum_, angular_momentum_, velocity_, omega_;
    float rest_ = 0;  // RigidBody+0x90
    float lift_ = 0;  // +0x174: stands this much higher than it is drawn
    GroundHit ground_;
    Vec3 ground_point_;
    bool has_ground_ = false, on_ground_ = false, at_wall_ = false, lost_ = false;
    double since_hit_ = 0, at_rest_ = 0;
};

}  // namespace nfsu
