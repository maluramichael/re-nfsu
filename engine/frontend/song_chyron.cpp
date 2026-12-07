#include "frontend/song_chyron.h"

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

constexpr float kShownSeconds = 5.2f;  // 0x6b6adc
constexpr float kHideSeconds = 1.0f;   // 0x6b6ae0

}  // namespace

SongChyron::SongChyron(const FengPackage* package)
    : package_(package ? std::make_unique<FengPackage>(*package) : nullptr) {}

void SongChyron::run_all(const char* script) {
    const uint32_t hash = feng_hash(script);
    for (size_t i = 0; i < player_->object_count(); ++i) player_->run_script(int(i), hash);
}

void SongChyron::show(const std::string& title, const std::string& artist) {
    if (!package_) return;
    player_ = std::make_unique<PackagePlayer>(*package_);
    set_named_text(*player_, "TrackTitle", title);
    set_named_text(*player_, "ArtistName", artist);
    set_named_text(*player_, "AlbumTitle", std::string());
    run_all("Show");
    age_ = 0;
}

void SongChyron::update(float seconds) {
    if (!player_) return;
    const bool shown = age_ <= kShownSeconds;
    age_ += seconds;
    player_->update(seconds * 1000.0f);
    if (shown && age_ > kShownSeconds) run_all("Hide");
    if (age_ > kShownSeconds + kHideSeconds) player_.reset();
}

}  // namespace nfsu::frontend
