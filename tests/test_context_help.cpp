// Context help at the pointer (PCHelp::UpdateMouseTooltip 0x41e670): PC_ContextHelp.fng is a permanent package with
// string object ContextHelp; after one second on a string object with flag 0x10 it shows PCHELP_<SL label name>.
// The shipped PC packages carry the PCHELP_ texts only as placeholders and set no such flag, so the marker is added
// to a copy of a real screen package here.
#include <memory>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "core/hash.h"
#include "frontend/context_help.h"
#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/feng_text.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "frontend/menu_mouse.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

namespace {

std::vector<Font> english_fonts(const std::string& game_dir) {
    std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    for (const Font& f : load_fonts(ChunkFile::load(path_join(game_dir, "Global/GLOBALA.BUN")))) fonts.push_back(f);
    return fonts;
}

}  // namespace

NFSU_TEST_DATA(context_help_tooltip) {
    const LanguageTable language = LanguageTable::load(ChunkFile::load(path_join(game_dir, "Languages/English.bin")));
    const std::vector<Font> fonts = english_fonts(game_dir);
    const std::vector<FengPackage> packages =
        load_feng_packages(ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc")));
    const FengPackage* help_package = find_package(packages, "PC_ContextHelp.fng");
    const FengPackage* screen_package = find_package(packages, "MU_Main_PC.fng");
    check(help_package != nullptr && screen_package != nullptr, "PC_ContextHelp.fng und MU_Main_PC.fng vorhanden");
    if (!help_package || !screen_package) return;
    check(find_named(PackagePlayer(*help_package), "ContextHelp") >= 0, "CONTEXTHELP-Objekt im Paket");
    check(language.find(string_hash("PCHELP_QUICK_RACE")) != nullptr, "PCHELP_QUICK_RACE im Sprachtext");

    FengPackage marked = *screen_package;
    int help_on_page = -1;
    for (int i = 0; i < int(marked.objects.size()); ++i) {
        FengObject& o = marked.objects[size_t(i)];
        if (o.type != ObjectType::String || o.name != "Options") continue;
        o.flags |= 0x10;
        o.label_name = "QUICK_RACE";
        help_on_page = i;
        break;
    }
    check(help_on_page >= 0, "Options object marked as help");
    if (help_on_page < 0) return;
    PackagePlayer page(marked);
    const MenuMouse measure({}, &fonts, &language);
    const std::optional<MenuRect> r = measure.rect(page, help_on_page);
    check(r.has_value(), "the help object has a rectangle");
    if (!r) return;
    MenuPointer pointer;
    pointer.x = (r->x0 + r->x1) * 0.5f;
    pointer.y = (r->y0 + r->y1) * 0.5f;
    pointer.inside = true;
    ContextHelp help(help_package);
    help.update(pointer, {&page}, fonts, language, 0.5f);
    check(!help.visible(), "no tooltip before one second of rest");
    help.update(pointer, {&page}, fonts, language, 0.6f);
    check(help.visible() && help.player() != nullptr, "tooltip after one second");
    if (help.player()) {
        const int obj = find_named(*help.player(), "ContextHelp");
        check(obj >= 0 && help.player()->state(size_t(obj)).visible &&
                  help.player()->state(size_t(obj)).label_hash == string_hash("PCHELP_QUICK_RACE"),
              "ContextHelp visible with PCHELP_QUICK_RACE");
        const MenuMouse placed({}, &fonts, &language);
        if (const std::optional<MenuRect> box = placed.rect(*help.player(), obj))
            check(box->x0 >= -320.0f && box->x1 <= 320.0f && box->y0 >= -240.0f && box->y1 <= 240.0f,
                  "tooltip stays inside the 640 x 480 screen");
    }
    help.update(pointer, {&page}, fonts, language, 0.1f);
    check(help.visible(), "a pointer at rest on the same object keeps the tooltip");
    pointer.moved = true;
    help.update(pointer, {&page}, fonts, language, 0.1f);
    check(!help.visible(), "moving the pointer hides the tooltip and starts the second again");
    pointer.moved = false;
    help.update(pointer, {&page}, fonts, language, 0.5f);
    check(!help.visible(), "no tooltip before the second of rest is over");
    help.update(pointer, {&page}, fonts, language, 0.6f);
    check(help.visible(), "tooltip back after another second of rest");
    pointer.inside = false;
    help.update(pointer, {&page}, fonts, language, 0.1f);
    check(!help.visible(), "pointer leaving hides the tooltip");
}
