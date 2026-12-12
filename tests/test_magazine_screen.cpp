// MAGAZINES im Knotenpunkt (MU_UG_MagazineScreen.fng): Raster, Blättern, gesperrte und gewonnene Magazine.
#include <string>

#include "assets/chunk.h"
#include "assets/magazine_cover_data.h"
#include "assets/texture_pack.h"
#include "audio/race_sounds.h"
#include "audio/sound_bank.h"
#include "check.h"
#include "core/file.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"
#include "frontend/front_end_flow.h"
#include "game/career.h"
#include "game/magazine_cover.h"
#include "scene/fe_scene.h"

using namespace nfsu;
using namespace nfsu::frontend;
using nfsu::test::check;

// Jeder Platz hat ein Vorschaubild, das in den Menütexturen liegt.
NFSU_TEST_DATA(magazine_screen_icons) {
    const MagazineCoverData d = load_magazine_cover_data(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    std::vector<uint32_t> wanted;
    bool all = true;
    for (int slot = 0; slot < kMagazineSlots; ++slot) {
        wanted.push_back(magazine_icon_texture(d, slot));
        all = all && wanted.back() != 0;
    }
    check(all, "jeder Platz hat eine Magazinmarke");
    check(wanted[0] == string_hash("MAG_ICONS_MODIFIEDMAG") && wanted[23] == string_hash("MAG_ICONS_IMPORTTUNER"),
          "Platz 0 und 23 tragen die Marke des Originals");
    for (const char* rel :
         {"Global/GLOBALA.BUN", "Languages/LanguageTextures.bin", "Global/GLOBALB.BUN", "FrontEnd/FrontB.lzc"}) {
        for (const TextureImage& t : load_texture_packs(ChunkFile::load(path_join(game_dir, rel)), &wanted))
            for (uint32_t& w : wanted)
                if (w == t.hash) w = 0;
    }
    bool loaded = true;
    for (const uint32_t w : wanted) loaded = loaded && w == 0;
    check(loaded, "alle Vorschaubilder liegen in den Menütexturen");
}

NFSU_TEST_DATA(magazine_screen_grid) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    Career c(load_career_events(frontb), load_upgrade_prices(frontb));
    c.new_game("MIATA", 1, 9500);
    c.grant_magazine(1);
    c.magazine_shown(1);
    flow.set_career(&c);
    flow.open_underground_menu();
    flow.update(500);
    const int button = flow.player().package().find_object(feng_hash("Magazines"));
    for (int i = 0; i < 8 && flow.player().focus() != button; ++i) flow.press(MenuKey::Down);
    for (int i = 0; i < 4 && flow.player().focus() != button; ++i) flow.press(MenuKey::Right);
    check(flow.player().focus() == button, "Magazines im Knotenpunkt anwählbar");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgMagazineList, "Magazines öffnet MU_UG_MagazineScreen");
    const PackagePlayer& page = flow.player();
    const auto shown = [&](const char* name) { return page.state(size_t(find_named(page, name))).visible; };
    const auto label = [&](uint32_t object) {
        return page.state(size_t(page.package().find_object(object))).label_hash;
    };
    check(shown("locked_icon_01") && !shown("Mag_Icons_Header_01") && shown("Mag_Icons_Header_02") &&
              !shown("locked_icon_02"),
          "nur das gewonnene Magazin zeigt sein Bild");
    check(label(0xf9baaa4e) == 0xd1431c0b && !shown("mouse_over_U"), "gesperrt: Ersatztitel, kein Pfeil nach oben");
    check(shown("mouse_over_D"), "Pfeil nach unten steht beim Öffnen");
    check(shown("gritty_graf_bg"), "deckender Hintergrund");
    flow.take_ui_sounds();
    flow.press(MenuKey::Accept);
    check(flow.take_ui_sounds() == std::vector<UiSound>{UiSound::Refused}, "gesperrtes Magazin lehnt ab");
    flow.press(MenuKey::Right);
    check(flow.magazines().cell() == 1 && label(0xf9baaa4e) == magazine_name_key(1), "rechts: gewonnenes Magazin");
    flow.press(MenuKey::Down);
    check(shown("mouse_over_U") && shown("mouse_over_D"), "Zellwechsel nach unten zeigt beide Pfeile");
    for (int i = 0; i < 19; ++i) flow.press(MenuKey::Down);
    check(flow.magazines().first() == 20 && flow.magazines().cell() == 6,
          "unten: letzte Seite, die leere achte Zelle weicht nach links");
    flow.take_ui_sounds();
    flow.press(MenuKey::Right);
    check(flow.take_ui_sounds() == std::vector<UiSound>{UiSound::Refused} && flow.magazines().cell() == 6,
          "rechts neben Zelle 6 ist Schluss");
    check(shown("Mag_Number_07") && !shown("Mag_Number_08") && !shown("MagThumb08") && !shown("mouse_over_D"),
          "die achte Zelle ist leer, kein Pfeil nach unten");
    for (int i = 0; i < 20; ++i) flow.press(MenuKey::Up);
    check(flow.magazines().first() == 0 && flow.magazines().cell() == 0, "wieder oben");
    check(!shown("mouse_over_U") && shown("mouse_over_D"), "oben angekommen: nur der Pfeil nach unten");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::UgMenu, "zurück in den Knotenpunkt");
}

// "View Magazine": Titelseite mit dem Auto von damals, Kamera aus der Pose, Zurück in die Liste; Wahl im Spielstand.
NFSU_TEST_DATA(magazine_screen_cover) {
    FrontEndFlow flow = FrontEndFlow::load(game_dir);
    const ChunkFile frontb = ChunkFile::load(path_join(game_dir, "FrontEnd/FrontB.lzc"));
    Career c(load_career_events(frontb), load_upgrade_prices(frontb));
    c.new_game("MIATA", 1, 9500);
    flow.set_career(&c);
    c.grant_magazine(0);
    c.magazine_shown(0);
    flow.open_underground_menu();
    flow.update(500);
    const int button = flow.player().package().find_object(feng_hash("Magazines"));
    for (int i = 0; i < 8 && flow.player().focus() != button; ++i) flow.press(MenuKey::Down);
    for (int i = 0; i < 4 && flow.player().focus() != button; ++i) flow.press(MenuKey::Right);
    flow.press(MenuKey::Accept);
    c.new_game("SKYLINE", 1, 9500);  // löscht die Magazine
    c.grant_magazine(0);
    const std::string saved = c.save();
    check(saved.find("\ncover 0 ") != std::string::npos, "Titelseite steht im Spielstand");
    Career loaded(load_career_events(frontb), load_upgrade_prices(frontb));
    check(loaded.load(saved) && loaded.save() == saved, "Spielstand mit Titelseite lädt unverändert");

    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgCover && flow.shown_car() == "SKYLINE", "View Magazine zeigt das Auto");
    const CoverPose* pose = flow.cover_pose();
    check(pose != nullptr && flow.background() != nullptr, "Kamerapose und Hintergrundpaket");
    if (!pose) return;
    const FeCameraParams cam = FeCameraParams::pose(pose->values);
    check(cam.fov > 10 && cam.fov < 120 && cam.distance > 1 && cam.distance < 20, "Pose ergibt eine Kamera");
    const PackagePlayer& page = flow.player();
    const int front = find_named(page, "MagazineFront"), text = find_named(page, "MagazineText");
    check(front >= 0 && page.state(size_t(front)).texture_hash != 0, "Zeitschriftenkopf gesetzt");
    check(text >= 0 && !page.state(size_t(text)).visible, "keine Schlagzeile (Tabelle 2 ist leer)");
    check(find_named(*flow.background(), "MagazineBack") >= 0, "Hintergrundbild im hinteren Paket");
    flow.press(MenuKey::Accept);
    check(flow.screen() == Screen::UgCover, "nur Zurück verlässt die Titelseite");
    flow.press(MenuKey::Back);
    check(flow.screen() == Screen::UgMagazineList && flow.cover_pose() == nullptr, "zurück in die Liste");
}

// Der Ablehnton (Ton 7 der Menüs) liegt in der Tonbank der Menüs.
NFSU_TEST_DATA(magazine_screen_sound) {
    const audio::SoundBank bank = audio::SoundBank::load(path_join(game_dir, "Sound/GLOBAL/FE_COMMON_MB.abk"));
    check(bank.find_slot(audio::menu_sample(audio::MenuSound::Refused).slot) != nullptr, "Platz des Ablehntons belegt");
}
