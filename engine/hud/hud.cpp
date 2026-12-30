#include "hud/hud.h"

#include <stdexcept>

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"

namespace nfsu::hud {
namespace {

// Texturen: INGAMEB.BUN (HUD-Bilder, CAR_MARKER, START_LINE), DYNTEX.BIN (Zifferblätter 3RDPERSON_<n>LINES/RED),
// HUDTEX.BIN, GLOBALA.BUN und LanguageTextures.bin (Schriften), Tracks/TEX<id>TRACK.BIN (TRACK<id>_MAP),
// GLOBALB.BUN (WHITE16X16, 45CORNER der Pause- und Ergebnisbildschirme).
TextureCache load_textures(GfxDevice* device, const std::string& data_dir, int track_id) {
    TextureCache cache(device);
    const std::string files[] = {"Global\\GLOBALA.BUN",
                                 "Languages\\LanguageTextures.bin",
                                 "Global\\INGAMEB.BUN",
                                 "Global\\HUDTEX.BIN",
                                 "Global\\DYNTEX.BIN",
                                 "Global\\GLOBALB.BUN",
                                 "Tracks\\TEX" + std::to_string(track_id) + "TRACK.BIN"};
    for (const std::string& rel : files) {
        const std::string path = path_join(data_dir, rel);
        if (!file_exists(path)) {
            log_line("HUD: %s fehlt", rel.c_str());
            continue;
        }
        cache.add_all(load_texture_packs(ChunkFile::load(path)));
    }
    return cache;
}

std::vector<frontend::Font> load_all_fonts(const std::string& data_dir, const std::string& language) {
    std::vector<frontend::Font> fonts =
        frontend::load_fonts(ChunkFile::load(path_join(data_dir, "Languages\\" + language + ".bin")));
    for (frontend::Font& f : frontend::load_fonts(ChunkFile::load(path_join(data_dir, "Global\\GLOBALA.BUN"))))
        fonts.push_back(std::move(f));
    return fonts;
}

}  // namespace

std::vector<frontend::FengPackage> load_ingame_packages(const std::string& data_dir) {
    std::vector<frontend::FengPackage> out =
        frontend::load_feng_packages(ChunkFile::load(path_join(data_dir, "Global\\INGAMEB.BUN")));
    // The question of QUIT on the pages after the race.
    const std::vector<frontend::FengPackage> global =
        frontend::load_feng_packages(ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN")));
    if (const frontend::FengPackage* p = frontend::find_package(global, "GenericDialog.fng")) out.push_back(*p);
    return out;
}

const frontend::FengPackage& single_race_package(const std::vector<frontend::FengPackage>& packages) {
    // Player-Konstruktor 0x42b0d0 baut HudManager 0x4a8e40 mit "HUD_SingleRace.fng" (0x6ca92c) im Einzelspiel.
    const frontend::FengPackage* p = frontend::find_package(packages, "HUD_SingleRace.fng");
    if (!p) throw std::runtime_error("INGAMEB.BUN: HUD_SingleRace.fng fehlt");
    return *p;
}

int choose_map_mode(const HudSettings& settings) {
    if (settings.split_player == 0) return select_map_mode(settings.saved_map_mode);
    return settings.drag ? kMapModeOff : select_split_map_mode(settings.saved_map_mode, settings.drift);
}

Hud::Hud(GfxDevice* device, const std::string& data_dir, int track_id, const HudSettings& settings,
         const std::string& language)
    : device_(device),
      textures_(load_textures(device, data_dir, track_id)),
      fonts_(load_all_fonts(data_dir, language)),
      language_(frontend::LanguageTable::load(ChunkFile::load(path_join(data_dir, "Languages\\" + language + ".bin")))),
      packages_(load_ingame_packages(data_dir)),
      renderer_(device),
      map_renderer_(device),
      screen_renderer_(device) {
    const std::vector<frontend::FengPackage> global =
        frontend::load_feng_packages(ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN")));
    chyron_ = frontend::SongChyron(frontend::find_package(global, "Chyron.fng"));
    // Im Driftrennen baut der Player-Konstruktor den HudManager mit HUD_Drift.fng (Paket in INGAMEB.BUN).
    const frontend::FengPackage* drift = settings.drift ? frontend::find_package(packages_, "HUD_Drift.fng") : nullptr;
    if (settings.drift && !drift) throw std::runtime_error("INGAMEB.BUN: HUD_Drift.fng fehlt");
    // Im Drag drag_HUD_test.fng (Spieler-Konstruktor 0x42b3e4).
    const frontend::FengPackage* drag =
        settings.drag ? frontend::find_package(packages_, "drag_HUD_test.fng") : nullptr;
    if (settings.drag && !drag) throw std::runtime_error("INGAMEB.BUN: drag_HUD_test.fng fehlt");
    // Two players: their own packages, in every mode (Player constructor 0x42b370).
    const frontend::FengPackage* split = nullptr;
    if (settings.split_player != 0) {
        const char* name = settings.split_player == 1 ? "2PHudTop.fng" : "2PHudBot.fng";
        split = frontend::find_package(packages_, name);
        if (!split) throw std::runtime_error(std::string("INGAMEB.BUN: missing ") + name);
    }
    model_ = std::make_unique<HudModel>(split   ? *split
                                        : drift ? *drift
                                        : drag  ? *drag
                                                : single_race_package(packages_),
                                        settings);
    model_->measure_with(&fonts_, &language_);
    // TrackMap 0x58e540: Textur bStringHash("TRACK%d_MAP"), Rahmen aus der Streckenliste, Platzhalter aus dem Paket.
    map_texture_ = string_hash("TRACK" + std::to_string(track_id) + "_MAP");
    has_map_ =
        model_->screen().find("track_map_placeholder") >= 0 &&
        load_track_map_bounds(ChunkFile::load(path_join(data_dir, "Global\\GLOBALB.BUN")), track_id, map_bounds_);
    if (has_map_ || model_->track_line_shown())
        build_map();
    else
        log_line("HUD: keine Karte für Strecke %d", track_id);
    log_line("HUD: %u Texturen, %u Schriften, Karte %s", unsigned(textures_.size()), unsigned(fonts_.size()),
             map_ ? "da" : "fehlt");
}

void Hud::build_map() {
    const HudScreen& screen = model_->screen();
    const int placeholder = screen.find("track_map_placeholder");
    const WorldTransform w = screen.world(placeholder);
    const frontend::ObjectData d = screen.data(placeholder);
    // map+0x68 = Position x + 320 (0x6cc910), +0x6c = y + 240 (0x6cc91c), +0x70/+0x74 = Size * 0.5.
    map_ = std::make_unique<TrackMapView>(map_bounds_, choose_map_mode(model_->settings()), w.origin_x + 320.0f,
                                          w.origin_y + 240.0f, d.f(frontend::data_offset::Size) * 0.5f,
                                          d.f(frontend::data_offset::Size + 1) * 0.5f);
    if (model_->track_line_shown()) map_->set_line(screen.world(screen.find("track_map_line")).origin_x + 320.0f);
}

void Hud::set_options(const GameOptions& options) {
    const int map_mode = model_->settings().saved_map_mode;
    const bool line = model_->track_line_shown();
    model_->set_options(options);
    if (model_->track_line_shown() != line || (has_map_ && model_->settings().saved_map_mode != map_mode)) build_map();
}

void Hud::draw_package(const frontend::PackagePlayer& player, const ScreenRect& screen) {
    screen_renderer_.draw(player, {&textures_, &fonts_, &language_}, screen);
}

void Hud::draw_pointer(const frontend::MenuPointer& pointer, const ScreenRect& screen) {
    if (pointer.inside) frontend::draw_menu_pointer(screen_renderer_, textures_, pointer, screen);
}

const frontend::FengPackage* Hud::package(const std::string& name) const {
    return frontend::find_package(packages_, name);
}

void Hud::set_car(float max_rpm, float redline_rpm) {
    GfxTexture* const fallback = textures_.find(0);
    model_->choose_tach_faces(max_rpm, redline_rpm, [&](uint32_t h) { return textures_.find(h) != fallback; });
}

void Hud::update(const HudState& state, float dt_seconds) {
    model_->update(state, dt_seconds);
    if (map_) map_->update(state, dt_seconds);
    if (screen_) screen_->update(dt_seconds * 1000.0f);
    chyron_.update(dt_seconds);
    last_ = state;
}

frontend::PackagePlayer* Hud::show_screen(const std::string& package) {
    screen_.reset();
    if (package.empty()) return nullptr;
    const frontend::FengPackage* p = frontend::find_package(packages_, package);
    if (!p) throw std::runtime_error("INGAMEB.BUN: " + package + " fehlt");
    screen_ = std::make_unique<frontend::PackagePlayer>(*p);
    return screen_.get();
}

void Hud::draw(const ScreenRect& screen) {
    const frontend::FengAssets assets{&textures_, &fonts_, &language_};
    renderer_.draw(model_->screen(), assets, screen);
    // TrackMap::Draw 0x58e810 läuft nur mit Kartenobjekt (+0xbc), Textur gefunden (+0xbc = 0 sonst) und Bit 1.
    const bool drawable = map_ && (map_->is_line() || textures_.find(map_texture_) != textures_.find(0));
    if (drawable && (model_->mask().lo & 1)) map_renderer_.draw(*map_, last_, textures_, map_texture_, screen);
    if (screen_) screen_renderer_.draw(*screen_, assets, screen);
    if (chyron_.player()) screen_renderer_.draw(*chyron_.player(), assets, screen);
}

}  // namespace nfsu::hud
