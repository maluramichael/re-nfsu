#include "frontend/menu_bar.h"

#include <string>
#include <string_view>

#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

struct Entry {
    const char* tag;
    const char* prefix;  // of the objects that make up the entry
    const char* button;  // clickable area: MultiButton for everything in the upper right field
    const char* text;    // lights up
    BarAction action;
};
constexpr const char* kDecalColourPrefix = "decalcolor_";
constexpr Entry kEntries[] = {
    {"back_tag", "Back_", "Back_button", "Back_text", BarAction::Back},
    {"next_tag", "Next_", "Next_button", "Next_text", BarAction::Next},
    {"quit_tag", "Quit_", "Quit_button", "Quit_text", BarAction::Quit},
    {"changecolor_tag", "changecolor_", "Changecolor_button", "ChangeColor_text", BarAction::Next},
    {"customize_tag", "customize_", "MultiButton", "Customize_text", BarAction::Extra},
    {"defaultcontsettings_tag", "default_", "MultiButton", "Default_text", BarAction::Extra},
    {"DecalColor_tag", kDecalColourPrefix, "MultiButton", "DecalColor_text_01", BarAction::Extra},
    {"stock_tag", "stock_", "MultiButton", "Stock_text", BarAction::Extra},
    {"DeleteProfile_tag", "deleteprofile_", "MultiButton", "DeleteProfile_text", BarAction::DeleteProfile},
};
constexpr int kEntryCount = int(sizeof(kEntries) / sizeof(kEntries[0]));

std::string lower(std::string s) {
    for (char& c : s)
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
    return s;
}

// The original hides BottomMenu and BottomMenu_1 of the screen (0x4f7f60). The packages still carry the hints of the
// consoles ("Help", "Customize Car", icons of their buttons), which would show through the bar: they go too, as texts
// and "Help" groups in the field of the bar.
void hide_console_help(PackagePlayer& screen) {
    for (size_t i = 0; i < screen.object_count(); ++i) {
        const FengObject& o = screen.package().objects[i];
        const bool covered = o.name == "BottomMenu" || o.name == "BottomMenu_1";
        if (o.parent >= 0 && !covered) continue;
        const float x = o.data.f(data_offset::Position), y = o.data.f(data_offset::Position + 1);
        const bool help = o.type == ObjectType::Group && lower(o.name).rfind("help", 0) == 0;
        const bool in_field = x < -130 && y > 188 && y < 218;
        if (covered || ((help || o.type == ObjectType::String) && in_field)) screen.set_visible(int(i), false);
    }
}

}  // namespace

std::unique_ptr<MenuBar> MenuBar::for_screen(const FengPackage* bar, PackagePlayer& screen) {
    if (!bar || find_named(screen, "DisplayMenuBar") < 0) return nullptr;
    auto out = std::make_unique<MenuBar>(*bar);
    for (int e = 0; e < kEntryCount; ++e)
        if (find_named(screen, kEntries[e].tag) >= 0) out->shown_ |= 1u << e;
    const std::vector<FengObject>& objects = bar->objects;
    for (size_t i = 0; i < objects.size(); ++i) {
        if (objects[i].parent >= 0) continue;
        const std::string name = lower(objects[i].name);
        bool wanted = false;
        for (int e = 0; e < kEntryCount; ++e)
            wanted = wanted || ((out->shown_ & (1u << e)) && name.rfind(lower(kEntries[e].prefix), 0) == 0);
        // DecalColor has two captions in the same place, one per colour.
        out->player_.set_visible(int(i), wanted && objects[i].name != "DecalColor_text_02");
    }
    hide_console_help(screen);
    return out;
}

bool MenuBar::has(BarAction action) const {
    for (int e = 0; e < kEntryCount; ++e)
        if ((shown_ & (1u << e)) && kEntries[e].action == action) return true;
    return false;
}

void MenuBar::hide(BarAction action) {
    for (int e = 0; e < kEntryCount; ++e) {
        if (!(shown_ & (1u << e)) || kEntries[e].action != action) continue;
        shown_ &= ~(1u << e);
        for (size_t i = 0; i < player_.object_count(); ++i) {
            const FengObject& o = player_.package().objects[i];
            if (o.parent < 0 && lower(o.name).rfind(lower(kEntries[e].prefix), 0) == 0)
                player_.set_visible(int(i), false);
        }
    }
}

void MenuBar::offer_decal_colour(DecalColour colour) {
    for (int e = 0; e < kEntryCount; ++e) {
        if (!(shown_ & (1u << e)) || std::string_view(kEntries[e].prefix) != kDecalColourPrefix) continue;
        show_named(player_, "DecalColor_text_01", colour == DecalColour::White);
        show_named(player_, "DecalColor_text_02", colour == DecalColour::Black);
    }
}

void MenuBar::send(int entry, uint32_t message) {
    if (entry >= 0) player_.send(find_named(player_, kEntries[entry].text), message);
}

std::optional<BarAction> MenuBar::point(const MenuMouse& mouse) {
    int hit = -1;
    for (int e = 0; e < kEntryCount && hit < 0; ++e)
        if ((shown_ & (1u << e)) && mouse.in_rect(player_, kEntries[e].button)) hit = e;
    if (hit != lit_) {
        send(lit_, message::Unhighlight);
        send(hit, message::Highlight);
        lit_ = hit;
    }
    if (hit < 0) return std::nullopt;
    return kEntries[hit].action;
}

std::unique_ptr<PackagePlayer> ask(const FengPackage& dialog, uint32_t message) {
    auto out = std::make_unique<PackagePlayer>(dialog);
    out->set_label(find_named(*out, "message_blurb"), message);
    out->set_label(find_named(*out, "button1"), 0x639);       // "OK"
    out->set_label(find_named(*out, "button2"), 0x541389e5);  // "Cancel"
    out->set_focus(find_named(*out, "button2"));
    return out;
}

std::unique_ptr<PackagePlayer> quit_question(const FengPackage& dialog) {
    return ask(dialog, 0xfd61c7e0);
}

bool choose_answer(PackagePlayer& question, MenuKey key) {
    if (key != MenuKey::Left && key != MenuKey::Right) return false;
    question.set_focus(find_named(question, key == MenuKey::Left ? "button1" : "button2"));
    return true;
}

bool answer_is_ok(const PackagePlayer& question) {
    return question.focus() == find_named(question, "button1");
}

}  // namespace nfsu::frontend
