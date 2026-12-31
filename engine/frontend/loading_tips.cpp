#include "frontend/loading_tips.h"

namespace nfsu::frontend {
namespace {

struct TipRow {
    LoadingTipPage page;
    int priority;
    int limit;  // shown at most this often, 0 = no limit
};

// Speed.exe 1.4, 0x6fa290 (22 rows of 0x24 bytes): picture +0x08, texts +0x0c and +0x10, priority +0x14, limit +0x18.
constexpr std::array<TipRow, kLoadingTips> kTips = {{
    {{"GAME_TIPS_RANKINGS", 0x76deb8d4, 0}, 2, 0},
    {{"GAME_TIPS_REPUTATION", 0xccc53962, 0xccc53963}, 2, 0},
    {{"GAME_TIPS_VINYL", 0x0efdf5e9, 0}, 2, 0},
    {{"GAME_TIPS_PARTS_PAINT", 0x17091e9c, 0}, 2, 0},
    {{"GAME_TIPS_CUSTOMIZE_HUD", 0xe699bcf2, 0}, 2, 0},
    {{"GAME_TIPS_STABILITY_CONTROL", 0x52607dcc, 0}, 2, 0},
    {{"GAME_TIPS_CUSTOMIZE", 0x8add839a, 0}, 2, 0},
    {{"GAME_TIPS_NEW_MODES", 0x15879258, 0}, 9, 0},
    {{"GAME_TIPS_DRIFT_SCORING", 0x71548510, 0}, 9, 0},
    // The row holds the text for a gamepad (0x8c0d7bb5), the page replaces it by the one for the keyboard (0x4de070).
    {{"GAME_TIPS_DRAG_STEERING", 0x70c47a47, 0}, 9, 0},
    {{"GAME_TIPS_SAM_TRIAL", 0xa9a879b3, 0}, 10, 0},
    {{"GAME_TIPS_JUNK_TRIAL", 0xd698800a, 0}, 10, 0},
    {{"GAME_TIPS_KNOCKOUT", 0x00ac19a5, 0x00ac19a6}, 10, 0},
    {{"GAME_TIPS_TOURNAMENTS", 0x80e29cc4, 0x80e29cc5}, 10, 0},
    {{"GAME_TIPS_NITROUS", 0xf22344fb, 0xf22344fc}, 11, 8},
}};
constexpr int kShownWrap = 255;  // the counter starts again there (0x4dd35b)

// Values of CareerEvent::kind and CareerEvent::mode (assets/track_data.h).
constexpr uint32_t kTournament = 1, kJunkman = 2, kSamantha = 3;
constexpr uint32_t kDrag = 1, kSprint = 2, kDrift = 3, kKnockout = 5;

}  // namespace

const LoadingTipPage& loading_tip_page(LoadingTip tip) {
    return kTips[size_t(tip)].page;
}

void LoadingTips::mark_general() {
    for (const LoadingTip tip :
         {LoadingTip::Reputation, LoadingTip::Vinyl, LoadingTip::Paint, LoadingTip::CustomHud, LoadingTip::Stability})
        mark(tip);
}

void LoadingTips::mark_new_nitrous(int level, int& highest) {
    if (level <= highest) return;
    highest = level;
    mark(LoadingTip::Nitrous);
}

void LoadingTips::mark_for_quick_race(QuickRaceMode mode, int nitrous_level) {
    for (Row& row : rows_) row.marked = false;
    if (mode == QuickRaceMode::Drift) mark(LoadingTip::Drift);
    if (mode == QuickRaceMode::Drag) mark(LoadingTip::Drag);
    if (mode == QuickRaceMode::Drift || mode == QuickRaceMode::Drag) mark(LoadingTip::NewModes);
    if (mode == QuickRaceMode::LapKnockout) mark(LoadingTip::Knockout);
    if (mode == QuickRaceMode::SeveralTracks) mark(LoadingTip::Tournament);
    mark_new_nitrous(nitrous_level, quick_race_nitrous_);
    mark_general();
}

void LoadingTips::mark_for_career(const CareerEvent& event, const CareerTipFacts& facts) {
    for (Row& row : rows_) row.marked = false;
    if (event.id == 0) return;  // the first race starts from the main menu and marks only its own tip (0x4b382d)
    if (event.mode == kDrift) mark(LoadingTip::Drift);
    if (event.mode == kDrag) mark(LoadingTip::Drag);
    if (event.mode == kDrift || event.mode == kDrag) mark(LoadingTip::NewModes);
    if (event.mode == kKnockout) mark(LoadingTip::Knockout);
    if (event.kind == kJunkman) mark(LoadingTip::Junkman);
    if (event.kind == kSamantha && event.mode == kSprint) mark(LoadingTip::Samantha);
    if (event.kind == kTournament) mark(LoadingTip::Tournament);
    if (facts.has_rankings) mark(LoadingTip::Rankings);
    if (facts.can_customize) mark(LoadingTip::Customize);
    mark_new_nitrous(facts.nitrous_level, career_nitrous_);
    mark_general();
}

const LoadingTipPage* LoadingTips::choose() {
    int best_score = 0;
    size_t best = kLoadingTips;
    for (size_t i = 0; i < kLoadingTips; ++i) {
        const TipRow& tip = kTips[i];
        if (!rows_[i].marked || (tip.limit > 0 && rows_[i].shown >= tip.limit)) continue;
        const int score = tip.priority * 256 + kShownWrap - rows_[i].shown;
        if (score <= best_score) continue;
        best_score = score;
        best = i;
    }
    if (best == kLoadingTips) return nullptr;
    rows_[best].shown = (rows_[best].shown + 1) % kShownWrap;
    return &kTips[best].page;
}

}  // namespace nfsu::frontend
