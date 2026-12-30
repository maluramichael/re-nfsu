// The damage one sees in a drag race: hits of the simulation -> scene/car_damage -> car models and flying glass.
#include "race_mode.h"

namespace nfsu::app {
namespace {

// Group of the emitters (names 0x6f1bc8). Mirrors and plates have a name there too, but no emitters in the game files.
const char* glass_effect(BreakablePart part) {
    switch (part) {
        case BreakablePart::HeadlightLeft:
            return "CARFX_BREAK_HEADLIGHT_LEFT";
        case BreakablePart::HeadlightRight:
            return "CARFX_BREAK_HEADLIGHT_RIGHT";
        case BreakablePart::BrakelightLeft:
            return "CARFX_BREAK_BRAKELIGHT_LEFT";
        case BreakablePart::BrakelightRight:
            return "CARFX_BREAK_BRAKELIGHT_RIGHT";
        case BreakablePart::WindowFront:
            return "CARFX_BREAK_WINDSHIELD";
        case BreakablePart::WindowRear:
            return "CARFX_BREAK_WINDOW_REAR";
        case BreakablePart::WindowLeftFront:
            return "CARFX_BREAK_WINDOW_LEFT_FRONT";
        case BreakablePart::WindowLeftRear:
            return "CARFX_BREAK_WINDOW_LEFT_REAR";
        case BreakablePart::WindowRightFront:
            return "CARFX_BREAK_WINDOW_RIGHT_FRONT";
        case BreakablePart::WindowRightRear:
            return "CARFX_BREAK_WINDOW_RIGHT_REAR";
        default:
            return nullptr;
    }
}

}  // namespace

fx::BrokenLamps RaceSession::broken_lamps(const DamageStages& damage) {
    fx::BrokenLamps lamps;
    lamps.head_left = damage.lost(BreakablePart::HeadlightLeft);
    lamps.head_right = damage.lost(BreakablePart::HeadlightRight);
    lamps.tail_left = damage.lost(BreakablePart::BrakelightLeft);
    lamps.tail_right = damage.lost(BreakablePart::BrakelightRight);
    return lamps;
}

void RaceSession::update_damage() {
    for (size_t k = 0; k < damage_.size(); ++k) {
        CarDamage& damage = damage_[k];
        damage.set_enabled(ctx_.settings.options.drag_damage);
        for (const BodyHit& hit : sim_->take_hits(k)) damage.hit(hit.point, hit.impulse);
        const DragCar& car = sim_->drag()->car(k);
        if (car.status == kDragTotaled) {
            damage.total();
            if (car.hit_car && k < players_) damage.break_all();  // 0x466309: only the car of a human
        }
        const std::vector<BrokenPart> broken = damage.show();
        models_[k]->set_damage(damage.shown());
        for (const BrokenPart& b : broken)
            if (const char* effect = glass_effect(b.part))
                for (size_t p = 0; p < players_; ++p)
                    views_[p].fx->break_glass(effect, *sim_->racer(k).vehicle, b.place, b.strength);
    }
}

}  // namespace nfsu::app
