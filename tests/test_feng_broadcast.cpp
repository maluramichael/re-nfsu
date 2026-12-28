// Script events with target 0 reach every object of the package (Speed.exe 1.4, 0x4f0b00) and fade the pages in.
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_player.h"
#include "frontend/feng_text.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

constexpr uint32_t kShowParts = 0x1234, kUnknown = 0x5678;
constexpr uint32_t kColorTrack = 6, kColorBytes = 16;
constexpr int kFrame = 20;  // ms

Script script_named(uint32_t hash, uint32_t length, uint32_t alpha, uint32_t chain = 0) {
    Script s;
    s.hash = hash;
    s.length = length;
    s.chain = chain;
    Track color;
    color.param_type = kColorTrack;
    color.param_size = kColorBytes;
    color.base.value = {0, 0, 0, alpha};
    s.tracks.push_back(color);
    return s;
}

// Hidden until kShowParts comes.
FengObject fading_part(uint32_t guid) {
    FengObject o;
    o.guid = guid;
    o.scripts = {script_named(script::Init, 0, 255, script::kHide), script_named(script::kHide, 0, 0),
                 script_named(script::kAppear, 100, 200), script_named(script::Highlight, 0, 255),
                 script_named(script::Unhighlight, 0, 200)};
    o.handlers = {{kShowParts, {{0, script::kAppear, 0}}},
                  {message::Highlight, {{0, script::Highlight, 0}}},
                  {message::Unhighlight, {{0, script::Unhighlight, 0}}}};
    return o;
}

// The first object sends the messages and has no handler of its own, as in the original packages.
FengPackage fading_page() {
    FengPackage page;
    FengObject sender;
    sender.guid = 1;
    sender.scripts = {script_named(script::Init, 1000, 255)};
    sender.scripts[0].events = {{kUnknown, 0, 100}, {kShowParts, 0, 300}};
    FengObject bystander;
    bystander.guid = 2;
    bystander.scripts = {script_named(script::kAppear, 100, 77)};
    page.objects = {sender, fading_part(3), bystander, fading_part(4)};
    return page;
}

int alpha(const PackagePlayer& page, int object) {
    return page.state(static_cast<size_t>(object)).data.i(data_offset::Color + 3);
}

void run(PackagePlayer& page, int ms) {
    for (int t = 0; t < ms; t += kFrame) page.update(static_cast<float>(kFrame));
}

}  // namespace

NFSU_TEST(feng_broadcast_reaches_all_objects) {
    const FengPackage package = fading_page();
    PackagePlayer page(package);
    run(page, 280);
    check(alpha(page, 1) == 0 && alpha(page, 3) == 0, "hidden before the message");
    run(page, 40);
    check(alpha(page, 1) == 200 && alpha(page, 3) == 200, "both objects with a handler run APPEAR");
    check(page.state(1).time == page.state(3).time, "and both start at the same time");
    check(page.state(2).script == nullptr && alpha(page, 2) == 0, "an object without a handler does not");
}

NFSU_TEST(feng_broadcast_keeps_the_highlight) {
    const FengPackage package = fading_page();
    PackagePlayer page(package);
    page.set_focus(1);
    run(page, 280);
    check(alpha(page, 1) == 0, "the chosen row waits like the others");
    page.set_focus(3);
    run(page, 60);
    check(alpha(page, 3) == 200, "fades in with the others");
    run(page, 200);
    check(alpha(page, 3) == 255 && alpha(page, 1) == 200, "then only the row chosen by now lights up");
    page.set_focus(1);
    check(alpha(page, 1) == 255, "after that a highlight works at once");
}

NFSU_TEST_DATA(feng_pages_fade_in) {
    const std::vector<FengPackage> packages =
        load_feng_packages(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    struct Page {
        const char* package;
        const char* part;
        int message_ms;
    };
    for (const Page& p :
         {Page{"PC_LoadSave.fng", "title", 1000}, Page{"PC_LoadSave.fng", "GameID_08", 1400},
          Page{"PC_keyboard_config.fng", "Throttle_text", 300}, Page{"PC_joypad_config.fng", "Pause_map", 300},
          Page{"MU_OnlineGameModeSelect.fng", "RoomName_DATA05", 1400}}) {
        const FengPackage* package = find_package(packages, p.package);
        check(package != nullptr, p.package);
        if (!package) continue;
        PackagePlayer page(*package);
        const int part = find_named(page, p.part);
        run(page, p.message_ms - kFrame);
        check(page.world(part).color[3] <= 1, std::string(p.package) + ": hidden at first: " + p.part);
        run(page, 200);
        check(page.world(part).color[3] > 100, std::string(p.package) + ": faded in: " + p.part);
    }
}
