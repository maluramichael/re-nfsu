#pragma once
// A street prop as a rigid body (smokeable). Speed.exe 1.4: step 0x597420, rest rules 0x597fa0/0x597ea0/0x597b80, hit
// 0x597980. docs/module-street-props.md.
#include <vector>

#include "assets/street_props.h"
#include "physics/body_touch.h"
#include "physics/convex_hull.h"
#include "physics/hull_gap.h"
#include "physics/rigid_body.h"
#include "physics/track_collision.h"

namespace nfsu {

enum class PropState {
    Standing,  // not hit yet, no physics
    Loose,     // falls or flies
    Resting,   // lies still until the next hit
};

// 0x467ca0: a polygon counts as the front of a body 1 m deep or as thin.
enum class PolygonForm { Thin, Body };

// A track polygon near a prop. The original keeps such a pair for as long as the two boxes overlap (0x420380).
struct PropGround {
    uint32_t polygon = 0;
    Vec3 normal;
    float plane_d = 0;
    std::vector<Vec3> corners;  // first those of the polygon, then the same ones at the back of its body (0x46a440)
    rigid::ContactMaterial material;
    int contacts = 0;          // in this frame
    float side = 0;            // -1: it holds the prop from behind. 0 until the first contact (+0x274)
    double contact_age = -1;   // s, below 0 without a contact
    double since_impulse = 0;  // s
    // Where the last search found the two closest, as indices, and as what it took the polygon.
    std::vector<size_t> corners_prop, corners_track;
    PolygonForm form = PolygonForm::Thin;
};

class PropBody {
public:
    // shape: nullptr takes the box of the game. world may scale the model. ground: raises a prop that stands in it.
    PropBody(const StreetPropClass& type, const CollisionShape* shape, const Mat4& world, const GroundSource& ground);
    // Air holds it back (0x597390).
    void set_drag(bool on) { drag_ = on; }

    void step(float dt, const TrackCollision& collision);

    PropState state() const { return state_; }
    // Holds like a post: standing, and only an impulse of this size breaks it off.
    bool fixed() const { return state_ == PropState::Standing && release_limit_ > 0; }
    // A hit on this fixed prop at r from the centre of mass, normal: the impulse on the prop without friction. Below
    // the limit it holds and returns 1. Else it breaks off, its foot pushes back once more, and it returns the share of
    // the impulse with friction that the caller applies to both bodies. The rest of the contact follows with the
    // velocities from before the hit: 0x46bae0 reads them anew, but they only change after its last pass (0x46b5e0).
    [[nodiscard]] float hold_or_release(Vec3 r, Vec3 normal);

    // Impulse at r from the centre of mass. The prop comes loose.
    void apply_impulse(Vec3 r, Vec3 impulse);
    // This loose prop against another one that stands, lies or flies. dt: the step both have just moved by. True if
    // they touched.
    bool collide(PropBody& other, float dt);
    // A car touched it: it does not come to rest at once (+0x16c, 0x5980d0).
    void note_car() { since_car_ = since_touch_ = 0; }
    float inv_mass() const { return inv_mass_; }
    float impulse_term(Vec3 r, Vec3 n) const;  // 1/m + n·((I⁻¹(r×n))×r) between bodies, see the .cpp
    Vec3 velocity_at(Vec3 r) const { return velocity_ + cross(omega_, r); }
    rigid::ContactMaterial material() const { return material_; }
    uint32_t surface() const { return surface_; }  // StreetPropClass::surface
    // Touched a wall a moment ago (counter +0x130, 0x465640; a contact lives 0.3 s, 0x7000d8).
    bool at_wall() const { return since_wall_ <= kContactTime; }

    Vec3 position() const { return position_; }  // centre of mass
    void set_position(Vec3 p) { position_ = p; }
    Vec3 velocity() const { return velocity_; }
    Vec3 spin() const { return omega_; }
    Vec3 axis(int k) const { return axis_[k]; }
    const ConvexHull& hull() const { return hull_; }  // from the centre of mass, along the axes
    const HullLines& edge_lines() const { return edge_lines_; }

    Mat4 world_matrix() const;
    double seconds_since_release() const { return since_release_; }  // +0x168
    double seconds_at_rest() const { return at_rest_; }
    bool lost() const { return lost_; }  // fell out of the world

private:
    static constexpr double kContactTime = 0.3;  // s, 0x7000d8

    void raise_out_of(const GroundSource& ground);
    bool out_of_world(const TrackCollision& collision) const;
    void advance(float t);  // 0x597420
    void substep(float h);
    void refresh();  // velocity and spin from the momenta
    Vec3 to_world(Vec3 v) const { return axis_[0] * v.x + axis_[1] * v.y + axis_[2] * v.z; }
    Vec3 spin_from(Vec3 angular_momentum) const;
    void push(Vec3 r, Vec3 impulse);  // without waking it
    void settle();
    // A contact lives on for 0.3 s after its last impulse, whatever it was with (+0x1c).
    bool touching() const { return since_touch_ <= kContactTime; }

    // prop_ground.cpp
    struct Pose {
        Vec3 position, axis[3], velocity;
    };
    struct GroundTouch;
    void find_ground(float dt, const TrackCollision& collision);
    void meet_ground();
    void take_contact(PropGround& ground, const GroundTouch& touch);
    Pose pose_before(float back) const;
    HullGap gap_to(PropGround& ground, PolygonForm form, const Pose& pose) const;
    bool overlaps(PropGround& ground) const;
    Vec3 way_out(PropGround& ground, const Pose& pose, HullGap& gap) const;
    GroundTouch touch_of(PropGround& ground) const;

    ConvexHull hull_;
    HullLines edge_lines_;
    Vec3 origin_;  // of the model, from the centre of mass, along the axes
    Vec3 scale_{1, 1, 1};
    float mass_ = 0, inv_mass_ = 0;
    float inv_inertia_[3][3] = {};
    rigid::ContactMaterial material_;
    float release_limit_ = 0;
    Vec3 class_centre_;  // StreetPropClass::centre_of_mass as in the file: model axes, not scaled
    uint32_t surface_ = 0;

    PropState state_ = PropState::Standing;
    Vec3 position_, axis_[3], momentum_, angular_momentum_, velocity_, omega_;
    float rest_ = 0;  // RigidBody+0x90
    float lift_ = 0;  // +0x174: stands this much higher than it is drawn
    std::vector<PropGround> near_;
    float start_height_ = 0;  // of the centre of mass where it stood
    bool drag_ = false, lost_ = false;
    bool still_ = false;   // so slow that it was stopped (+0x4c4 is 2), rests once its contact is old enough
    Pose start_;           // of the last step (+0x80, +0xc0, +0xd0)
    float last_step_ = 0;  // s, +0x70
    double since_release_ = 0, since_car_ = 1e9, since_wall_ = 1e9, since_touch_ = 1e9, touch_age_ = 0, at_rest_ = 0;
};

}  // namespace nfsu
