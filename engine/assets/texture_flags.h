#pragma once
#include <cstdint>
#include <unordered_map>

#include "assets/chunk.h"

namespace nfsu {

// Alpha-Angaben aus einem TPK-Record (0x33310004, 0x7c Byte).
struct TextureAlpha {
    // +0x56: Speed.exe liest dieses Byte am Texturobjekt. Solid_QueueGroups 0x40c910 wählt bei != 0 einen anderen
    // Effekt, RenderQueue_BindMaterial 0x40f3d0 schaltet Alphablending ein und das Tiefenschreiben aus (Caliko06
    // render_pc.md, Dekompilat decomp_0x401000_0x4a6800.c). Werte in den Daten: 0, 1, 2, 6; was 2 und 6 anders
    // machen, ist offen. Dass das Texturobjekt der Record selbst ist, ist vermutet; gestützt durch die Daten: gesetzt
    // bei WINDOW*, DRIVER, *_BADGING, *_DOORLINE, GRILL_02, nicht bei CARBOTTOM, *_TIRE, *_HEADLIGHT_OFF.
    uint8_t blend = 0;
    // +0x55: vermutet Alphanutzung (0 keine, 1 Ausstanzen, 2 weich). Wert 1 tragen 79 Texturen, alle ohne Blend-Byte,
    // z. B. RX7_TIRE (DXT1 mit 1-Bit-Alpha: die Ecken der Rad-Rückwand sind durchsichtig). Nicht im Code belegt.
    uint8_t usage = 0;
};

// Alpha-Angaben aller Texturen einer Datei, Schlüssel = Texturhash (Record +0x24).
std::unordered_map<uint32_t, TextureAlpha> load_texture_alpha(const ChunkFile& file);

}  // namespace nfsu
