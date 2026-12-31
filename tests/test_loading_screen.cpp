// The page shown while a race loads and the choice of its tip (Speed.exe 1.4, 0x4dd290 and 0x4df710).
#include <cstdlib>
#include <optional>
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_renderer.h"
#include "frontend/loading_screen.h"
#include "frontend/loading_tips.h"
#include "gfx/device.h"
#include "gfx/texture_cache.h"
#include "platform/window.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

bool is(const LoadingTipPage* page, LoadingTip tip) {
    return page == &loading_tip_page(tip);
}

std::string name_of(const LoadingTipPage* page) {
    return page ? page->picture : "no tip";
}

CareerEvent career_event(uint32_t id, uint32_t kind, uint32_t mode) {
    CareerEvent e;
    e.id = id;
    e.kind = kind;
    e.mode = mode;
    return e;
}

std::optional<LoadingTip> first_career_tip(const CareerEvent& event, const CareerTipFacts& facts = {}) {
    LoadingTips tips;
    tips.mark_for_career(event, facts);
    const LoadingTipPage* page = tips.choose();
    for (size_t i = 0; i < kLoadingTips; ++i)
        if (is(page, LoadingTip(i))) return LoadingTip(i);
    return std::nullopt;
}

std::string text_of(const LoadingScreen& screen, const char* object) {
    const PackagePlayer& page = screen.player();
    const int o = page.package().find_object(feng_hash(object));
    if (o < 0) return "(missing)";
    std::string text;
    for (const char16_t c : object_text(page.package().objects[size_t(o)], page.state(size_t(o)), &screen.language()))
        text += c < 128 ? char(c) : '?';
    return text;
}

float alpha_of(const LoadingScreen& screen, const char* object) {
    const int o = screen.player().package().find_object(feng_hash(object));
    return o < 0 ? -1 : screen.player().world(o).color[3];
}

}  // namespace

NFSU_TEST(loading_tip_quick_race_turns) {
    LoadingTips tips;
    check(tips.choose() == nullptr, "nothing marked: no tip");
    const LoadingTip general[] = {LoadingTip::Reputation, LoadingTip::Vinyl,     LoadingTip::Paint,
                                  LoadingTip::CustomHud,  LoadingTip::Stability, LoadingTip::Reputation};
    for (const LoadingTip wanted : general) {
        tips.mark_for_quick_race(QuickRaceMode::Circuit, 0);
        const LoadingTipPage* page = tips.choose();
        check(is(page, wanted), "equal priority: the least shown, then the first row (" + name_of(page) + ")");
    }
}

NFSU_TEST(loading_tip_quick_race_modes) {
    LoadingTips tips;
    const auto next = [&](QuickRaceMode mode) {
        tips.mark_for_quick_race(mode, 0);
        return tips.choose();
    };
    check(is(next(QuickRaceMode::Drift), LoadingTip::NewModes), "drift: first the tutorial videos");
    check(is(next(QuickRaceMode::Drift), LoadingTip::Drift), "then the angle");
    check(is(next(QuickRaceMode::Drag), LoadingTip::Drag), "drag: the videos were shown already, so the lanes");
    check(is(next(QuickRaceMode::LapKnockout), LoadingTip::Knockout), "lap knockout");
    check(is(next(QuickRaceMode::LapKnockout), LoadingTip::Knockout), "its priority wins every time");
    check(is(next(QuickRaceMode::SeveralTracks), LoadingTip::Tournament), "several tracks");
    check(is(next(QuickRaceMode::FreeRun), LoadingTip::Reputation), "free run: only the general ones");
}

NFSU_TEST(loading_tip_nitrous_limit) {
    LoadingTips tips;
    const auto next = [&](int level) {
        tips.mark_for_quick_race(QuickRaceMode::LapKnockout, level);
        return tips.choose();
    };
    check(is(next(1), LoadingTip::Nitrous), "first nitrous beats everything");
    check(is(next(1), LoadingTip::Knockout), "the same level again does not count");
    check(is(next(3), LoadingTip::Nitrous), "a higher level does");
    check(is(next(2), LoadingTip::Knockout), "a lower one does not");
    for (int level = 4; level < 10; ++level) check(is(next(level), LoadingTip::Nitrous), "up to eight times");
    check(is(next(10), LoadingTip::Knockout), "the ninth time is over the limit");
}

NFSU_TEST(loading_tip_career) {
    check(!first_career_tip(career_event(0, 0, 0)), "first race: no tip on the PC page");
    check(first_career_tip(career_event(1, 0, 0)) == LoadingTip::Reputation, "circuit");
    check(first_career_tip(career_event(9, 1, 1)) == LoadingTip::Tournament, "a tournament beats its drag race");
    check(first_career_tip(career_event(9, 2, 0)) == LoadingTip::Junkman, "T.J.");
    check(first_career_tip(career_event(9, 3, 2)) == LoadingTip::Samantha, "Samantha, sprint");
    check(first_career_tip(career_event(9, 3, 0)) == LoadingTip::Reputation, "Samantha, no sprint");
    check(first_career_tip(career_event(9, 0, 5)) == LoadingTip::Knockout, "knockout");
    CareerTipFacts facts;
    facts.has_rankings = true;
    check(first_career_tip(career_event(9, 0, 0), facts) == LoadingTip::Rankings, "event 6 won: the rankings first");
    facts = {};
    facts.nitrous_level = 1;
    check(first_career_tip(career_event(9, 1, 0), facts) == LoadingTip::Nitrous, "nitrous before the tournament");

    LoadingTips tips;
    facts = {};
    facts.can_customize = true;
    const std::vector<LoadingTip> order = {LoadingTip::Reputation, LoadingTip::Vinyl,     LoadingTip::Paint,
                                           LoadingTip::CustomHud,  LoadingTip::Stability, LoadingTip::Customize};
    for (const LoadingTip wanted : order) {
        tips.mark_for_career(career_event(9, 0, 0), facts);
        const LoadingTipPage* page = tips.choose();
        check(is(page, wanted), "event 5 won: the garage takes its turn (" + name_of(page) + ")");
    }
}

NFSU_TEST_DATA(loading_page_tips) {
    LoadingScreen screen(game_dir, "English");
    check(alpha_of(screen, "generic_loading_bar") > 100, "the bar is there");
    check(alpha_of(screen, "Steering_L_text") < 2, "the list of actions stays invisible, as its scripts say");
    const int tip_group = screen.player().package().find_object(feng_hash("Game_Tips"));
    check(tip_group >= 0 && !screen.player().state(size_t(tip_group)).visible, "no tip");
    for (size_t i = 0; i < kLoadingTips; ++i) {
        const LoadingTipPage& tip = loading_tip_page(LoadingTip(i));
        screen.show(&tip);
        bool found = false;
        for (const TextureImage& image : screen.images()) found = found || image.hash == string_hash(tip.picture);
        check(found, std::string("picture ") + tip.picture);
        check(!text_of(screen, "DragBlurb_A").empty() && alpha_of(screen, "DragBlurb_A") > 250,
              std::string("text of ") + tip.picture);
        check(text_of(screen, "DragBlurb_B").empty() == (tip.second_text == 0),
              std::string("second line of ") + tip.picture);
    }
    screen.show(&loading_tip_page(LoadingTip::Drag));
    check(text_of(screen, "DragBlurb_A").rfind("Tap the directional key", 0) == 0, "drag: the text for the keyboard");
}

// Draws the page hidden and looks for the picture of the tip in the middle. NFSU_FRONTEND_SHOT=<folder> keeps the
// pictures.
NFSU_TEST_DATA(loading_page_picture) {
    const bool shown = false;
    const Window window("nfsu loading page test", 1024, 768, shown);
    Device device(window.handle(), 1024, 768);
    LoadingScreen screen(game_dir, "English");
    TextureCache textures(device.get());
    textures.add_all(screen.images());
    FengRenderer renderer(device.get());
    const auto picture = [&](const char* file, const LoadingTipPage* tip) {
        screen.show(tip);
        std::vector<uint8_t> bgra;
        check(device.begin_frame(0xff000000), "the picture begins");
        renderer.draw(screen.player(), {&textures, &screen.fonts(), &screen.language()},
                      full_screen(device.width(), device.height()));
        device.end_frame();
        if (const char* const dir = std::getenv("NFSU_FRONTEND_SHOT"); dir && *dir)
            check(device.save_screenshot(path_join(dir, file)), file);
        check(device.read_back_buffer(bgra), "the picture can be read");
        return bgra;
    };
    const std::vector<uint8_t> none = picture("loading_no_tip.bmp", nullptr);
    const std::vector<uint8_t> nitrous = picture("loading_nitrous.bmp", &loading_tip_page(LoadingTip::Nitrous));
    const std::vector<uint8_t> vinyl = picture("loading_vinyl.bmp", &loading_tip_page(LoadingTip::Vinyl));
    const auto changed = [&](const std::vector<uint8_t>& a, const std::vector<uint8_t>& b, int y0, int y1) {
        size_t pixels = 0;
        for (int y = y0; y < y1; ++y)
            for (int x = 0; x < device.width(); ++x) {
                const size_t at = size_t(y * device.width() + x) * 4;
                pixels += a[at] != b[at] || a[at + 1] != b[at + 1] || a[at + 2] != b[at + 2];
            }
        return pixels;
    };
    const int middle = device.height() / 2;
    check(changed(none, nitrous, middle - 100, middle + 100) > 50000, "a tip fills the middle of the page");
    check(changed(nitrous, vinyl, middle - 100, middle + 100) > 50000, "every tip has its own picture");
    check(changed(nitrous, vinyl, 0, device.height() / 5) == 0, "the bar and the top stay the same");
}
