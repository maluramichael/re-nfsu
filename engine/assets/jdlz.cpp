#include "assets/jdlz.h"

#include <algorithm>
#include <stdexcept>

namespace nfsu {
namespace {

// Acht Steuerbits aus einem Byte, das niedrigste zuerst. Über den Bits liegt eine 1 als Endmarke: Ist nur sie
// übrig, ist das Register leer und das nächste Byte des Stroms lädt es neu.
class ControlBits {
public:
    bool empty() const { return bits_ == 1u; }
    void load(uint8_t value) { bits_ = 0x100u | value; }
    bool take() {
        const bool set = (bits_ & 1u) != 0;
        bits_ >>= 1;
        return set;
    }

private:
    uint32_t bits_ = 1u;
};

// Gepackte Bytes nach dem Kopf, mit Grenzprüfung.
class Source {
public:
    explicit Source(ByteView data) : data_(data) {}
    bool has_more() const { return pos_ < data_.size; }
    uint8_t next() {
        if (pos_ >= data_.size) throw std::runtime_error("JDLZ-Strom zu kurz");
        return data_.data[pos_++];
    }

private:
    ByteView data_;
    size_t pos_ = 16;  // hinter dem Kopf
};

// The size in the header is not to be trusted, a broken one asks for 4 GB. The best a stream can do is 4098 bytes for
// a match of two. What is above the reserve still fits, the output then grows with the data.
constexpr size_t kMaxGrowth = 4098 / 2;
constexpr size_t kMaxReserve = size_t(16) << 20;

struct Match {
    size_t length;
    size_t distance;
};

// Rückverweis aus zwei Bytes. Nahe Form: oberes Halbbyte und zweites Byte geben 12 Bit Länge (ab 3), unteres
// Halbbyte den Abstand (1..16). Ferne Form: obere 3 Bit und zweites Byte geben 11 Bit Abstand (ab 17), untere
// 5 Bit die Länge (3..34).
Match decode_match(uint8_t first, uint8_t second, bool near_form) {
    if (near_form) return {((size_t(first >> 4) << 8) | second) + 3, size_t(first & 0x0Fu) + 1};
    return {size_t(first & 0x1Fu) + 3, ((size_t(first >> 5) << 8) | second) + 17};
}

}  // namespace

bool is_jdlz(ByteView d) {
    return d.size >= 16 && d.data[0] == 'J' && d.data[1] == 'D' && d.data[2] == 'L' && d.data[3] == 'Z';
}

// Zwei Steuerregister: "kind" sagt je Schritt Literal oder Rückverweis, "form" je Rückverweis nahe oder ferne
// Form. Am Anfang jedes Schritts wird jedes leere Register aus dem Strom nachgeladen, kind vor form, auch wenn
// der Schritt dann ein Literal ist.
std::vector<uint8_t> jdlz_decompress(ByteView d) {
    if (!is_jdlz(d)) throw std::runtime_error("kein JDLZ-Kopf");
    const size_t target = d.read<uint32_t>(8);
    if (target / kMaxGrowth > d.size)
        throw std::runtime_error("JDLZ: the stream is too short for the size in its header");
    std::vector<uint8_t> out;
    out.reserve((std::min)(target, kMaxReserve));

    Source src(d);
    ControlBits kind, form;
    while (out.size() < target && src.has_more()) {
        if (kind.empty()) kind.load(src.next());
        if (form.empty()) form.load(src.next());
        if (!kind.take()) {
            out.push_back(src.next());
            continue;
        }
        const uint8_t first = src.next();
        const uint8_t second = src.next();
        const Match m = decode_match(first, second, form.take());
        if (m.distance > out.size()) throw std::runtime_error("JDLZ-Rückverweis vor den Anfang");
        const size_t from = out.size() - m.distance;
        for (size_t n = 0; n < m.length; ++n) out.push_back(out[from + n]);  // Quelle darf das Ziel überlappen
    }
    if (out.size() < target) throw std::runtime_error("JDLZ-Strom endet vor der angegebenen Größe");
    out.resize(target);
    return out;
}

}  // namespace nfsu
