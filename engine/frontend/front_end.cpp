#include "frontend/front_end.h"

#include "assets/chunk.h"
#include "assets/texture_pack.h"
#include "core/file.h"
#include "core/log.h"
#include "frontend/career_map.h"

namespace nfsu::frontend {
namespace {

// Texturen der Menüs: GLOBALB.BUN (WHITE16X16, 45CORNER, NFSU_LOGO), GLOBALA.BUN (Schrift TT21I),
// FrontB.lzc (Pfeile, Kreise, Logos) und LanguageTextures.bin (übrige Schriften). Reihenfolge wie die
// Ladefolge in GameFlow (Caliko06 assets.md "GameFlow file order": GLOBALA + LANGUAGETEXTURES, GLOBALB, FRONTB).
// MAGAZINE_TEXTURES.BIN: Bilder der Magazin-Titelseiten (im Original erst beim Ansehen, 0x51bad0).
const char* const kTextureFiles[] = {"Global\\GLOBALA.BUN", "Languages\\LanguageTextures.bin", "Global\\GLOBALB.BUN",
                                     "FrontEnd\\FrontB.lzc", "FrontEnd\\MAGAZINE_TEXTURES.BIN"};

TextureCache load_textures(GfxDevice* device, const std::string& data_dir) {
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

FrontEnd::FrontEnd(GfxDevice* device, const std::string& data_dir, const std::string& language)
    : device_(device),
      textures_(load_textures(device, data_dir)),
      fonts_(load_all_fonts(data_dir, language)),
      flow_(FrontEndFlow::load(data_dir, language)),
      help_(flow_.package("PC_ContextHelp.fng")),
      renderer_(device) {}

void FrontEnd::handle_input(Window& window) {
    poll_front_end(input_, window, flow_);
    pointer_ = menu_pointer(window.take_mouse(), screen_);
    flow_.point(pointer_, &fonts_);
}

void FrontEnd::set_songs(const std::vector<SongName>& songs) {
    std::vector<SongText> texts;
    texts.reserve(songs.size());
    for (const SongName& song : songs) texts.push_back(song_text(song, fonts_, kTraxFields));
    flow_.set_songs(std::move(texts));
}

void FrontEnd::update(double dt_seconds) {
    flow_.update(static_cast<float>(dt_seconds * 1000.0));
    std::vector<const PackagePlayer*> pages;
    if (const PackagePlayer* dialog = flow_.dialog()) pages.push_back(dialog);
    if (const PackagePlayer* chyron = flow_.chyron()) pages.push_back(chyron);
    if (const PackagePlayer* bar = flow_.bar()) pages.push_back(bar);
    if (const PackagePlayer* middle = flow_.middle()) pages.push_back(middle);
    pages.push_back(&flow_.player());
    if (const PackagePlayer* back = flow_.background()) pages.push_back(back);
    help_.update(pointer_, pages, fonts_, flow_.language(), dt_seconds);
}

void FrontEnd::draw_pointer(const MenuPointer& pointer, const ScreenRect& screen) {
    if (pointer.inside) draw_menu_pointer(renderer_, textures_, pointer, screen);
}

void FrontEnd::draw_behind(const ScreenRect& screen) {
    if (const PackagePlayer* back = flow_.background())
        renderer_.draw(*back, FengAssets{&textures_, &fonts_, &flow_.language()}, screen);
}

void FrontEnd::draw(const ScreenRect& screen) {
    const FengAssets assets{&textures_, &fonts_, &flow_.language()};
    screen_ = screen;
    // Auf der Titelseite hat draw_behind den Hintergrund schon vor dem Auto gezeichnet.
    if (const PackagePlayer* back = flow_.background())
        if (!flow_.cover_pose()) renderer_.draw(*back, assets, screen);
    if (const PackagePlayer* middle = flow_.middle()) renderer_.draw(*middle, assets, screen);
    renderer_.draw(flow_.player(), assets, screen);
    if (const PackagePlayer* bar = flow_.bar()) renderer_.draw(*bar, assets, screen);
    if (const PackagePlayer* dialog = flow_.dialog()) renderer_.draw(*dialog, assets, screen);
    if (const PackagePlayer* chyron = flow_.chyron()) renderer_.draw(*chyron, assets, screen);
    if (help_.visible() && help_.player()) renderer_.draw(*help_.player(), assets, screen);
}

}  // namespace nfsu::frontend
