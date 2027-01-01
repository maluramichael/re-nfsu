#pragma once
// Level of the music in the menu: while a line is spoken it steps back. State 9 of the original's mixer (Speed.exe 1.4
// US: entered at 0x51c8ce, 0x4c5593 and 0x5138cb, left at 0x51d4bd once no line is left). docs/module-audio/music.md, "Level
// of the whole mix".
#include "audio/glide.h"

namespace nfsu::audio {

class MenuMix {
public:
    MenuMix() { music_.start(1, 1, 0); }

    // speaking: a line sounds or waits. speech_slider: 0..1, a quiet voice leaves the music alone.
    void update(bool speaking, float speech_slider, float dt);
    float music() const { return music_.value(); }  // 0..1

private:
    Glide music_;
    bool lowered_ = false;
};

}  // namespace nfsu::audio
