#include "audio/pt_header.h"

#include <stdexcept>
#include <string>

namespace nfsu::audio {
namespace {

// SNDI_getb 0x65fce0: big-endian, bei 1 bis 3 Byte vorzeichenbehaftet.
int32_t read_be(ByteView v, size_t offset, size_t n) {
    ByteView f = v.sub(offset, n);
    uint32_t u = 0;
    for (size_t i = 0; i < n; ++i) u = (u << 8) | f.data[i];
    if (n == 1 && u > 0x7f) return static_cast<int32_t>(u) - 0x100;
    if (n == 2 && u > 0x7fff) return static_cast<int32_t>(u) - 0x10000;
    if (n == 3 && u > 0x7fffff) return static_cast<int32_t>(u) - 0x1000000;
    return static_cast<int32_t>(u);
}

}  // namespace

SoundHeader parse_pt_header(ByteView view, size_t pt_offset) {
    if (view.read<uint8_t>(pt_offset) != 'P' || view.read<uint8_t>(pt_offset + 1) != 'T')
        throw std::runtime_error("Tonkopf ohne Kennung PT bei " + std::to_string(pt_offset));

    SoundHeader h;
    size_t o = pt_offset + 4;
    for (;;) {
        // SNDI_gettag 0x659c80: 0xFC ist Füllung, 0xFF beendet, 0xFD/0xFE tragen keinen Wert.
        uint8_t tag = view.read<uint8_t>(o);
        if (tag == 0xFC) {
            ++o;
            continue;
        }
        if (tag == 0xFF) break;
        ++o;
        if (tag == 0xFD || tag == 0xFE) continue;
        size_t len = view.read<uint8_t>(o);
        ++o;
        if (len == 0xFF) {  // lange Werte: Länge als 4 Byte big-endian
            len = static_cast<uint32_t>(read_be(view, o, 4));
            o += 4;
        }
        view.sub(o, len);  // prüft den Bereich auch für Werte, die wir überspringen
        if (len <= 4) {
            const int32_t v = len ? read_be(view, o, len) : 0;
            // Bedeutung der Tags laut SNDI_patchtohdr 0x655b80.
            switch (tag) {
                case 0x80:
                    h.version = static_cast<uint8_t>(v);
                    break;
                case 0x82:
                    h.channels = static_cast<uint8_t>(v);
                    break;
                case 0x84:
                    h.rate = static_cast<uint16_t>(v);
                    break;  // dort als 16-Bit-Wert gespeichert
                case 0x85:
                    h.sample_count = static_cast<uint32_t>(v);
                    break;
                case 0x86:
                    h.loop_start = static_cast<uint32_t>(v);
                    h.has_loop = true;
                    break;
                case 0x87:
                    h.loop_end = static_cast<uint32_t>(v);
                    h.has_loop = true;
                    break;
                case 0x88:
                    h.data_offset = static_cast<uint32_t>(v);
                    h.has_data_offset = true;
                    break;
                case 0xA0:
                    h.codec = static_cast<uint8_t>(v);
                    break;
                default:
                    break;  // 0x06 Priorität, 0x13, 0x0b, 0x8a, 0x9c.. Mischwerte: hier nicht gebraucht
            }
        }
        o += len;
    }
    if (h.channels == 0) throw std::runtime_error("Tonkopf mit 0 Kanälen bei " + std::to_string(pt_offset));
    if (h.rate == 0) throw std::runtime_error("Tonkopf mit Abtastrate 0 bei " + std::to_string(pt_offset));
    return h;
}

}  // namespace nfsu::audio
