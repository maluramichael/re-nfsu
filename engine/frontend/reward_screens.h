#pragma once
// The screens where TJ and Samantha give a unique part away (MU_UG_JunkmanGiveth.fng, MU_UG_SamanthaGiveth.fng), as the
// screen code of the original fills them: first a text over the page, then the row of parts with the marked one on the
// car. The rules are in game/reward_parts.h, the flow (question, leaving) in front_end_flow.cpp.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "frontend/feng_player.h"
#include "frontend/garage_screens.h"
#include "frontend/language.h"
#include "game/reward_parts.h"

namespace nfsu::frontend {

class RewardScreens {
public:
    // false: this event gives nothing (more). career has to outlive the screen.
    bool open(Career& career, const CareerEvent& event, std::unique_ptr<PartsShop> shop);
    void close();

    RewardGiver giver() const { return giver_; }
    const char* package() const;
    void setup(PackagePlayer& page, const LanguageTable& language);
    // The text "Select the unique ..." is still up: the row does not move yet.
    bool intro() const { return intro_; }
    void end_intro(PackagePlayer& page);
    // One part to the left or right, the row ends at both sides. false: nothing changed.
    bool move(int dx, PackagePlayer& page, const LanguageTable& language);
    // Own the marked part and fit it.
    void take();

    size_t count() const { return giver_ == RewardGiver::Junkman ? paths_.size() : parts_.size(); }
    size_t index() const { return index_; }
    // Marked performance path, -1 on Samantha's screen; marked body part, nullptr on TJ's.
    int path() const;
    const CarPart* part() const;
    // The career car with the marked part.
    CarPartChoices preview() const;
    GarageView view() const;

private:
    void show(PackagePlayer& page, const LanguageTable& language);

    Career* career_ = nullptr;
    std::unique_ptr<PartsShop> shop_;
    RewardGiver giver_ = RewardGiver::None;
    std::vector<int> paths_;
    std::vector<BodyOffer> parts_;
    size_t index_ = 0;
    bool intro_ = false;
};

}  // namespace nfsu::frontend
