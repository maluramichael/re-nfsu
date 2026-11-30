#include "assets/jdlz.h"

#include <stdexcept>

namespace nfsu {

bool is_jdlz(ByteView d) {
    return d.size >= 16 && d.data[0] == 'J' && d.data[1] == 'D' && d.data[2] == 'L' && d.data[3] == 'Z';
}

// Zwei Flag-Bytes steuern den Strom: flags1 Bit = Literal (0) oder Rückverweis (1),
// flags2 Bit wählt beim Rückverweis die kurze (12 Bit Länge, 4 Bit Abstand) oder lange Form
// (5 Bit Länge, 11 Bit Abstand ab 17). Jedes Flag-Byte wird mit 0x100 als Endmarke geladen.
std::vector<uint8_t> jdlz_decompress(ByteView d) {
    if (!is_jdlz(d)) throw std::runtime_error("kein JDLZ-Kopf");
    const uint32_t unpacked = d.read<uint32_t>(8);
    std::vector<uint8_t> out;
    out.reserve(unpacked);

    size_t ip = 16;
    uint32_t flags1 = 1, flags2 = 1;
    auto byte = [&](size_t at) -> uint8_t {
        if (at >= d.size) throw std::runtime_error("JDLZ-Strom zu kurz");
        return d.data[at];
    };

    while (ip < d.size && out.size() < unpacked) {
        if (flags1 == 1) flags1 = byte(ip++) | 0x100u;
        if (flags2 == 1) flags2 = byte(ip++) | 0x100u;
        if (flags1 & 1) {
            const uint8_t a = byte(ip), b = byte(ip + 1);
            size_t length, dist;
            if (flags2 & 1) {
                length = (b | ((a & 0xF0u) << 4)) + 3;
                dist = (a & 0x0Fu) + 1;
            } else {
                dist = (b | ((a & 0xE0u) << 3)) + 17;
                length = (a & 0x1Fu) + 3;
            }
            ip += 2;
            if (dist > out.size()) throw std::runtime_error("JDLZ-Rückverweis vor den Anfang");
            for (size_t i = 0; i < length; ++i) out.push_back(out[out.size() - dist]);
            flags2 >>= 1;
        } else {
            out.push_back(byte(ip++));
        }
        flags1 >>= 1;
    }
    if (out.size() < unpacked) throw std::runtime_error("JDLZ-Strom endet vor der angegebenen Größe");
    out.resize(unpacked);
    return out;
}

}  // namespace nfsu
