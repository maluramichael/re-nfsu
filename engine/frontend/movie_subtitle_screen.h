#pragma once
// The text line over a movie: object SubTitleString of the movie packages (MU_UG_NewCareerFMV.fng,
// MU_UG_MovieTheaterViewer.fng), lines and times from assets/movie_subtitles.h. Which languages show it decides the
// caller (core/language.h, shows_movie_subtitles).
#include <memory>
#include <string>
#include <vector>

#include "assets/movie_subtitles.h"
#include "frontend/feng_renderer.h"
#include "gfx/texture_cache.h"

namespace nfsu::frontend {

class MovieSubtitleScreen {
public:
    MovieSubtitleScreen(GfxDevice* device, const std::string& data_dir, const std::string& language);

    // The next movie, by its base name (media/movie_names.h). false: it has no lines.
    bool open(const std::string& movie);
    // seconds into the movie, dt since the last call. Returns the text when a new line starts, else nullptr.
    const std::u16string* update(double seconds, double dt);
    void draw(const ScreenRect& screen);

private:
    TextureCache textures_;
    std::vector<Font> fonts_;
    LanguageTable language_;
    std::vector<FengPackage> packages_;
    std::vector<MovieSubtitles> subtitles_;
    const MovieSubtitles* movie_ = nullptr;
    std::unique_ptr<PackagePlayer> player_;
    int line_ = -1;  // object SubTitleString
    uint32_t label_ = 0;
    FengRenderer renderer_;
};

}  // namespace nfsu::frontend
