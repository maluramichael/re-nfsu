#include "movie_mode.h"

#include <chrono>
#include <exception>

#include "audio/mixer.h"
#include "autopilot/autopilot.h"
#include "core/file.h"
#include "core/language.h"
#include "core/log.h"
#include "frontend/movie_subtitle_screen.h"
#include "game_audio.h"
#include "gfx/device.h"
#include "gfx/video_surface.h"
#include "gfx/viewport.h"
#include "media/ea_movie.h"
#include "media/movie_names.h"
#include "media/movie_player.h"
#include "media/yuv.h"
#include "platform/window.h"

namespace nfsu::app {
namespace {

// So weit schreibt die Tonausgabe voraus (audio/device.h: rund 100 ms vor dem Abspielzeiger).
constexpr double kAudioLead = 0.1;

double now_seconds() {
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

ModeRequest with_movies(const std::string& data_dir, const GameLanguage& language,
                        const std::vector<std::string>& names, ModeRequest then) {
    std::vector<std::string> files, played;
    const std::string folder = path_join(data_dir, "Movies");
    for (const std::string& name : names) {
        if (name.empty()) continue;
        std::string path = media::find_movie(folder, name, language);
        if (path.empty()) continue;
        files.push_back(std::move(path));
        played.push_back(name);
    }
    if (files.empty()) return then;
    ModeRequest r;
    r.mode = "movie";
    r.movies = std::move(files);
    r.movie_names = std::move(played);
    r.then = std::make_shared<const ModeRequest>(std::move(then));
    return r;
}

MovieMode::MovieMode(Context& ctx, const ModeRequest& request)
    : ctx_(ctx), files_(request.movies), names_(request.movie_names) {
    if (request.then)
        then_ = *request.then;
    else
        then_.mode = "menu";
    ctx.audio.stop_all();
    ctx.window.set_escape_closes(false);
    ctx.window.set_title("nfsu");
    if (shows_movie_subtitles(ctx.language)) {
        try {
            subtitles_ = std::make_unique<frontend::MovieSubtitleScreen>(ctx.device.get(), ctx.options.data_dir,
                                                                         ctx.language.name);
        } catch (const std::exception& e) {
            log_line("Film: no subtitles (%s)", e.what());
        }
    }
    open_next();
}

MovieMode::~MovieMode() {
    close();
    ctx_.window.set_escape_closes(true);
}

void MovieMode::close() {
    if (movie_ && player_) {
        const size_t n = player_->decoded_frames();
        log_line("Film: %u von %u Bildern, %.1f s, Dekodieren und Wandeln im Mittel %.2f ms je Bild", unsigned(n),
                 unsigned(movie_->frame_count()), player_->seconds(), n ? decode_seconds_ * 1000.0 / double(n) : 0.0);
        // Proof of the movie sound in the real game flow (tests/test_movie_flow.cpp reads this line).
        if (voice_)
            log_line("Film: sound %.1f s given, %.1f s mixed, peak %.3f", sound_seconds_, voice_->mixed_seconds(),
                     double(voice_->mixed_peak()));
        else
            log_line("Film: no sound started");
    }
    if (voice_) voice_->stop();
    voice_.reset();
    surface_.reset();
    player_.reset();
    movie_.reset();
}

bool MovieMode::open_next() {
    close();
    while (next_ < files_.size()) {
        const std::string& path = files_[next_++];
        try {
            movie_ = std::make_unique<media::EaMovie>(read_file(path));
            player_ = std::make_unique<media::MoviePlayer>(*movie_);
            surface_ = std::make_unique<VideoSurface>(ctx_.device.get(), movie_->width(), movie_->height());
            sound_started_ = false;
            subtitled_ = subtitles_ && next_ <= names_.size() && subtitles_->open(names_[next_ - 1]);
            decode_seconds_ = 0;
            ctx_.window.forget_releases();
            log_line("Film: %s, %d x %d, %u Bilder, %.1f s", path.c_str(), movie_->width(), movie_->height(),
                     unsigned(movie_->frame_count()), movie_->duration());
            return true;
        } catch (const std::exception& e) {
            log_line("Film %s: %s", path.c_str(), e.what());
            close();
        }
    }
    return false;
}

void MovieMode::observe(autopilot::Scene& scene) const {
    scene.movie = true;
}

bool MovieMode::skip_wanted() {
    bool skip = false;
    // Alle abholen, damit nichts für den nächsten Film liegen bleibt.
    for (const int key : {VK_ESCAPE, VK_RETURN, VK_LBUTTON, VK_RBUTTON}) skip = ctx_.window.take_release(key) || skip;
    return skip;
}

// Neues Bild in die Textur. Die Zeit dafür zählt zur Dekodierzeit.
void MovieMode::upload() {
    uint8_t* pixels = nullptr;
    int pitch = 0;
    if (!surface_->lock(pixels, pitch)) return;
    media::yuv_to_bgra(*player_->frame(), pixels, pitch);
    surface_->unlock();
}

void MovieMode::start_sound() {
    sound_started_ = true;
    // Im Zeitraffer stumm: der Ton liefe nicht schneller mit und zöge das Bild zurück (Handbuch 28).
    if (!movie_->has_audio() || !ctx_.audio.available() || ctx_.options.time_scale != 1) return;
    auto sound = std::make_shared<audio::PcmSound>(movie_->decode_audio());
    sound_seconds_ = sound->rate ? double(sound->frames()) / sound->rate : 0.0;
    voice_ = ctx_.audio.play_movie(std::move(sound));
}

void MovieMode::update(float dt) {
    if (done_) return;
    if (movie_ && skip_wanted()) {
        log_line("Film: übersprungen");
        open_next();
    }
    if (movie_) {
        try {
            double step = dt;
            if (!sound_started_) {
                // Ton und Bild zusammen beginnen; das erste dt gehört noch zum Laden.
                start_sound();
                step = 0;
            }
            const double begin = now_seconds();
            if (voice_ && !voice_->finished())
                player_->follow_audio(voice_->mixed_seconds() - (ctx_.audio.offline() ? 0.0 : kAudioLead));
            if (player_->advance(step)) {
                upload();
                decode_seconds_ += now_seconds() - begin;
            }
            if (subtitled_)
                if (const std::u16string* text = subtitles_->update(player_->seconds(), dt))
                    log_line("Film: subtitle at %.1f s: %s", player_->seconds(), frontend::to_utf8(*text).c_str());
            if (player_->finished()) open_next();
        } catch (const std::exception& e) {
            log_line("Film: %s", e.what());
            open_next();
        }
    }
    if (!movie_) {
        done_ = true;
        request(then_);
    }
}

void MovieMode::canvas_size(const std::string& name, int& width, int& height) {
    // LS_THXMovie.fng: thx_logo type 7, size 640 x 512, position (0, 0) in the 640 x 480 FEng screen.
    bool thx = name.size() == 8;
    if (thx) {
        static constexpr const char* kName = "thx_logo";
        for (size_t i = 0; i < 8; ++i) {
            char c = name[i];
            if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
            if (c != kName[i]) {
                thx = false;
                break;
            }
        }
    }
    width = 640;
    height = thx ? 512 : 480;
}

void MovieMode::draw() {
    if (!surface_ || !player_ || !player_->frame()) return;
    // Ohne Ganzzahlregel: beim Film darf nichts über den Rand ragen, und die Quelle ist ohnehin gestreckt.
    const ScreenRect screen = ui_rect(ctx_.device.width(), ctx_.device.height(), false);
    int cw = 640, ch = 480;
    if (next_ > 0 && next_ - 1 < names_.size()) canvas_size(names_[next_ - 1], cw, ch);
    ScreenRect target = screen;
    if (cw != kVirtualWidth || ch != kVirtualHeight) {
        const float sx = screen.w / float(kVirtualWidth), sy = screen.h / float(kVirtualHeight);
        // FEng object at position (0, 0) (centre of the screen), sized cw x ch.
        target.x = screen.x + (float(kVirtualWidth) * 0.5f - float(cw) * 0.5f) * sx;
        target.y = screen.y + (float(kVirtualHeight) * 0.5f - float(ch) * 0.5f) * sy;
        target.w = float(cw) * sx;
        target.h = float(ch) * sy;
        // The 640 x 512 object projects 16 virtual pixels above and below the 640 x 480 viewport; clip it there.
        GfxDevice* device = ctx_.device.get();
        device->set_scissor(int(screen.x), int(screen.y), int(screen.w), int(screen.h));
        device->set_scissor_enabled(true);
        surface_->draw(target);
        device->set_scissor_enabled(false);
    } else {
        surface_->draw(target);
    }
    if (subtitled_) subtitles_->draw(screen);
}

}  // namespace nfsu::app
