#pragma once
// The packings of the keys in an animation bank (EAGLAnim::FnAnimFactory::New 0x627b90 of Speed.exe 1.4).
#include <cstddef>
#include <vector>

#include "core/bytes.h"

namespace nfsu {

struct ClipTrack;

namespace clip_codec {

// Unpacks the part at this offset of a bank and appends its tracks. False: a packing the figures do not use.
[[nodiscard]] bool append_tracks(ByteView data, size_t at, std::vector<ClipTrack>& tracks);

}  // namespace clip_codec
}  // namespace nfsu
