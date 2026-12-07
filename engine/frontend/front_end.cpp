#include "frontend/front_end.h"

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/log.h"
#include "frontend/career_map.h"
#include "game/player_input.h"
#include "platform/window.h"

namespace nfsu::frontend {
namespace {

// Texturen der Menüs: GLOBALB.BUN (WHITE16X16, 45CORNER, NFSU_LOGO), GLOBALA.BUN (Schrift TT21I),
// FrontB.lzc (Pfeile, Kreise, Logos) und LanguageTextures.bin (übrige Schriften). Reihenfolge wie die
// Ladefolge in GameFlow (Caliko06 assets.md "GameFlow file order": GLOBALA + LANGUAGETEXTURES, GLOBALB, FRONTB).
const char* const kTextureFiles[] = {"Global\\GLOBALA.BUN", "Languages\\LanguageTextures.bin", "Global\\GLOBALB.BUN",
                                     "FrontEnd\\FrontB.lzc"};

TextureCache load_textures(IDirect3DDevice9* device, const std::string& data_dir) {
    TextureCache cache(device);
    for (const char* rel : kTextureFiles) {
        const std::vector<TextureImage> images = load_texture_packs(ChunkFile::load(path_join(data_dir, rel)));
        cache.add_all(images);
        log_line("Frontend: %u Texturen aus %s", unsigned(images.size()), rel);
    }
    // Streckenkarten der RACE MAP; der Rest von DYNTEX (Ladetipps, Drehzahlmesser) gehört nicht ins Menü.
    unsigned maps = 0;
    for (const TextureImage& image : load_texture_packs(ChunkFile::load(path_join(data_dir, "Global\\DYNTEX.BIN")))) {
        if (!is_track_map_texture(image.name)) continue;
        cache.add(image);
        ++maps;
    }
    log_line("Frontend: %u Streckenkarten aus Global\\DYNTEX.BIN", maps);
    return cache;
}

std::vector<Font> load_all_fonts(const std::string& data_dir, const std::string& language) {
    std::vector<Font> fonts = load_fonts(ChunkFile::load(path_join(data_dir, "Languages\\" + language + ".bin")));
    for (Font& f : load_fonts(ChunkFile::load(path_join(data_dir, "Global\\GLOBALA.BUN"))))
        fonts.push_back(std::move(f));
    return fonts;
}

}  // namespace

FrontEnd::FrontEnd(IDirect3DDevice9* device, const std::string& data_dir, const std::string& language)
    : device_(device),
      textures_(load_textures(device, data_dir)),
      fonts_(load_all_fonts(data_dir, language)),
      flow_(FrontEndFlow::load(data_dir, language)),
      renderer_(device) {}

void FrontEnd::handle_input(Window& window) {
    // Escape zählt nur auf der Profilseite (dort schließt es das Fenster nicht) und wirkt wie Zurück.
    const int vk[kKeys] = {VK_UP, VK_DOWN, VK_LEFT, VK_RIGHT, VK_RETURN, VK_BACK, 'C', 'D', 'Q', VK_ESCAPE};
    const MenuKey key[kKeys] = {MenuKey::Up,   MenuKey::Down,      MenuKey::Left,   MenuKey::Right, MenuKey::Accept,
                                MenuKey::Back, MenuKey::Customize, MenuKey::Delete, MenuKey::Quit,  MenuKey::Back};
    // Die Zeichen jedes Bild abholen: was vor der Eingabe getippt wurde (auch das Enter, das sie öffnet,
    // 0x7363a8), darf nicht im Namen landen.
    const std::string chars = window.take_chars();
    if (flow_.capturing()) {
        capture(window);
        // Die aufgenommene Taste darf nicht gleich auch das Menü steuern.
        for (int i = 0; i < kKeys; ++i) keys_[i] = window.key_down(vk[i]);
        return;
    }
    capturing_ = false;
    joystick_.reset();
    if (flow_.typing()) {
        // Beim Tippen zählen die Zeichen; als Tasten nur links und rechts für die Schreibmarke.
        for (int i = 0; i < kKeys; ++i) {
            const bool down = window.key_down(vk[i]);
            if (down && !keys_[i] && (key[i] == MenuKey::Left || key[i] == MenuKey::Right)) flow_.press(key[i]);
            keys_[i] = down;
        }
        for (const char c : chars) flow_.type_char(c);
        return;
    }
    for (int i = 0; i < kKeys; ++i) {
        const bool down = window.key_down(vk[i]);
        const bool escape_elsewhere = vk[i] == VK_ESCAPE && flow_.screen() != Screen::Profile;
        if (down && !keys_[i] && !escape_elsewhere) flow_.press(key[i]);
        keys_[i] = down;
    }
}

void FrontEnd::capture(const Window& window) {
    if (!capturing_) {
        // Was beim Beginn schon gedrückt ist (die Eingabetaste), zählt nicht.
        capturing_ = true;
        joy_ready_ = false;
        for (int k = 0; k < 256; ++k) held_[k] = window.key_down(k);
    }
    for (int k = 1; k < 256 && flow_.capturing(); ++k) {
        const bool down = window.key_down(k);
        if (down && !held_[k]) {
            if (k == VK_BACK)
                flow_.press(MenuKey::Back);
            else
                flow_.capture_key(k);
        }
        held_[k] = down;
    }
    if (!flow_.capturing() || !flow_.options().joypad_tab()) return;
    if (!joystick_) joystick_ = std::make_unique<Joystick>(window.handle());
    JoystickState now;
    if (!joystick_->poll(now)) return;
    if (!joy_ready_) {
        joy_before_ = now;
        joy_ready_ = true;
        return;
    }
    if (const JoyInput input = detect_joy_input(joy_before_, now)) flow_.capture_joy(input);
}

void FrontEnd::draw(const ScreenRect& screen) {
    const FengAssets assets{&textures_, &fonts_, &flow_.language()};
    if (const PackagePlayer* back = flow_.background()) renderer_.draw(*back, assets, screen);
    if (const PackagePlayer* middle = flow_.middle()) renderer_.draw(*middle, assets, screen);
    renderer_.draw(flow_.player(), assets, screen);
    if (const PackagePlayer* dialog = flow_.dialog()) renderer_.draw(*dialog, assets, screen);
}

}  // namespace nfsu::frontend
