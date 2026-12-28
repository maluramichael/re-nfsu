#pragma once
// Between the voices of a bank program (sound_patch.h) and the tones of our mixer.
#include "audio/sound_loop.h"
#include "audio/sound_patch.h"

namespace nfsu::audio {

// Direction parameter of the programs, 0..0xffff clockwise. angle: radians from the view, positive to the left
// (heard_angle in hearing.h).
int patch_azimuth(float angle);

// level: loudest volume of the bank in our mixer. A voice that is off has the volume 0.
LoopTone voice_tone(const PatchVoice& voice, Bank bank);

}  // namespace nfsu::audio
