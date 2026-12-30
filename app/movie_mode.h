#pragma once
// Modus "movie": spielt Filme nacheinander und geht dann in den Folgemodus. Bild im 4:3-Rechteck der
// Oberfläche (die Filmobjekte der .fng sind 640 x 480 groß, auch 512 x 256 wird darauf gezogen; LS_THXMovie.fng
// hat 640 x 512, oben und unten 16 Pixel beschnitten), außen schwarz. Esc, Eingabe oder Mausklick überspringen den
// laufenden Film (beim Loslassen, damit die Taste nicht im Menü ankommt).
#include <memory>
#include <string>
#include <vector>

#include "mode.h"

namespace nfsu {
class VideoSurface;
namespace audio {
class Voice;
}
namespace frontend {
class MovieSubtitleScreen;
}
namespace media {
class EaMovie;
class MoviePlayer;
}  // namespace media
}  // namespace nfsu

namespace nfsu::app {

// Der Wunsch "erst diese Filme, dann then". names sind Film- oder Grundnamen (media/movie_names.h); leere und
// fehlende fallen weg. Bleibt keiner übrig, kommt then unverändert zurück.
ModeRequest with_movies(const std::string& data_dir, const GameLanguage& language,
                        const std::vector<std::string>& names, ModeRequest then);

class MovieMode final : public Mode {
public:
    MovieMode(Context& ctx, const ModeRequest& request);
    ~MovieMode() override;
    const char* name() const override { return "movie"; }
    void update(float dt) override;
    void draw() override;
    void observe(autopilot::Scene& scene) const override;
    // Size of the film canvas of the original's .fng object: 640 x 512 for the THX film, else 640 x 480.
    static void canvas_size(const std::string& name, int& width, int& height);

private:
    bool open_next();  // false: kein Film mehr
    void close();
    bool skip_wanted();
    void upload();
    void start_sound();

    Context& ctx_;
    std::vector<std::string> files_, names_;
    std::unique_ptr<frontend::MovieSubtitleScreen> subtitles_;
    bool subtitled_ = false;  // the running movie has lines
    ModeRequest then_;
    size_t next_ = 0;
    bool done_ = false;

    std::unique_ptr<media::EaMovie> movie_;
    std::unique_ptr<media::MoviePlayer> player_;
    std::unique_ptr<VideoSurface> surface_;
    std::shared_ptr<audio::Voice> voice_;
    bool sound_started_ = false;
    double decode_seconds_ = 0;
    double sound_seconds_ = 0;  // length of the sound given to the mixer
};

}  // namespace nfsu::app
