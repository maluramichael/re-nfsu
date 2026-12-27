#include "frontend/movie_subtitle_screen.h"

#include "assets/texture_pack.h"
#include "core/file.h"
#include "frontend/feng_hash.h"

namespace nfsu::frontend {
namespace {

constexpr uint32_t kSubtitleChunk = 0x00039010;

}  // namespace

MovieSubtitleScreen::MovieSubtitleScreen(GfxDevice* device, const std::string& data_dir, const std::string& language)
    : textures_(device), renderer_(device) {
    // Only the fonts need textures.
    for (const char* rel : {"Global\\GLOBALA.BUN", "Languages\\LanguageTextures.bin"})
        textures_.add_all(load_texture_packs(ChunkFile::load(path_join(data_dir, rel))));
    const ChunkFile texts = ChunkFile::load(path_join(data_dir, "Languages\\" + language + ".bin"));
    fonts_ = load_fonts(texts);
    for (Font& f : load_fonts(ChunkFile::load(path_join(data_dir, "Global\\GLOBALA.BUN"))))
        fonts_.push_back(std::move(f));
    language_ = LanguageTable::load(texts);
    const ChunkFile frontb = ChunkFile::load(path_join(data_dir, "FrontEnd\\FrontB.lzc"));
    packages_ = load_feng_packages(frontb);
    frontb.walk([&](const Chunk& c, int) {
        if (c.id == kSubtitleChunk) subtitles_ = parse_movie_subtitles(c.payload);
    });
}

bool MovieSubtitleScreen::open(const std::string& movie) {
    player_.reset();
    label_ = 0;
    movie_ = find_subtitles(subtitles_, movie);
    if (!movie_ || movie_->lines.empty()) return false;
    // The viewer of the drag and drift explainers has its own package (0x4c3a40).
    const bool explainer = movie == "drift" || movie == "eng_drag";
    const FengPackage* package =
        find_package(packages_, explainer ? "MU_UG_MovieTheaterViewer.fng" : "MU_UG_NewCareerFMV.fng");
    if (!package) return false;
    player_ = std::make_unique<PackagePlayer>(*package);
    line_ = -1;
    for (size_t i = 0; i < player_->object_count(); ++i) {
        const bool text = player_->package().objects[i].hash == feng_hash("SubTitleString");
        player_->set_visible(int(i), text);  // the other object is the movie picture itself
        if (text) line_ = int(i);
    }
    if (line_ < 0) return false;
    player_->set_text(line_, u"");
    return true;
}

const std::u16string* MovieSubtitleScreen::update(double seconds, double dt) {
    if (!player_ || line_ < 0) return nullptr;
    player_->update(static_cast<float>(dt * 1000.0));  // the package scripts count in milliseconds
    const uint32_t label = subtitle_at(*movie_, seconds);
    if (label == label_) return nullptr;
    label_ = label;
    const std::u16string* text = language_.find(label);
    player_->set_text(line_, text ? *text : std::u16string());
    return text;
}

void MovieSubtitleScreen::draw(const ScreenRect& screen) {
    if (player_) renderer_.draw(*player_, FengAssets{&textures_, &fonts_, &language_}, screen);
}

}  // namespace nfsu::frontend
