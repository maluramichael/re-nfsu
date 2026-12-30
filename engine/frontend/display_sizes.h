#pragma once
// The five resolutions of PC_graphics.fng (Res_01..05) and three modern ones offered by re-nfsu.
namespace nfsu::frontend {

inline constexpr int kDisplaySizes[][2] = {{640, 480},   {800, 600},  {1024, 768},  {1280, 960},
                                           {1280, 1024}, {1600, 900}, {1600, 1200}, {1920, 1080}};
inline constexpr int kDisplaySizeCount = int(sizeof(kDisplaySizes) / sizeof(kDisplaySizes[0]));

}  // namespace nfsu::frontend
