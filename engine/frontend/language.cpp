#include "frontend/language.h"

#include <stdexcept>
#include <vector>

namespace nfsu::frontend {
namespace {
constexpr uint32_t kLanguageStrings = 0x00039000;

// Bytes -> Unicode über die Zeichentabelle (Caliko06 lang.py, Funktion text):
// < 0x80 ASCII; westliche Dateien haben höchstens 0x100 Zeichen, dort gilt das Byte selbst (Latin-1);
// in größeren Tabellen (Koreanisch) ist ein Byte >= 0x86 ein Index, 0x80..0x85 leitet zwei Bytes ein:
// Index = Folgebyte + (0x86 - Leitbyte) * 0x80.
std::u16string decode(ByteView text, const std::vector<char16_t>& charset) {
    std::u16string out;
    for (size_t i = 0; i < text.size; ++i) {
        const uint8_t c = text.data[i];
        if (c < 0x80 || charset.size() <= 0x100) {
            out.push_back(static_cast<char16_t>(c));
        } else if (c >= 0x86) {
            out.push_back(c < charset.size() ? charset[c] : u'?');
        } else if (i + 1 < text.size) {
            const size_t idx = size_t(text.data[i + 1]) + size_t(0x86 - c) * 0x80;
            out.push_back(idx < charset.size() ? charset[idx] : u'?');
            ++i;
        }
    }
    return out;
}

}  // namespace

LanguageTable LanguageTable::load(const ChunkFile& file) {
    for (const Chunk& c : file.top_level()) {
        if (c.id != kLanguageStrings) continue;
        const ByteView p = c.payload;
        const uint32_t charset_at = p.read<uint32_t>(0);
        const uint32_t count = p.read<uint32_t>(4);
        const uint32_t table_at = p.read<uint32_t>(8);
        const uint32_t strings_at = p.read<uint32_t>(12);
        const uint32_t charset_count = p.read<uint32_t>(charset_at);
        std::vector<char16_t> charset(charset_count);
        for (uint32_t k = 0; k < charset_count; ++k) charset[k] = p.read<uint16_t>(charset_at + 4 + size_t(k) * 2);

        LanguageTable t;
        t.strings_.reserve(count);
        for (uint32_t k = 0; k < count; ++k) {
            const uint32_t hash = p.read<uint32_t>(table_at + size_t(k) * 8);
            const size_t start = size_t(strings_at) + p.read<uint32_t>(table_at + size_t(k) * 8 + 4);
            if (start >= p.size) throw std::runtime_error(file.name() + ": Sprachtext außerhalb des Chunks");
            size_t end = start;
            while (end < p.size && p.data[end] != 0) ++end;
            t.strings_[hash] = decode(p.sub(start, end - start), charset);
        }
        return t;
    }
    throw std::runtime_error(file.name() + ": kein Sprachchunk 0x39000");
}

const std::u16string* LanguageTable::find(uint32_t hash) const {
    auto it = strings_.find(hash);
    return it == strings_.end() ? nullptr : &it->second;
}

bool LanguageTable::filled() const {
    size_t texts = 0;
    for (const auto& entry : strings_) texts += entry.second.empty() ? 0u : 1u;
    return texts * 2 > strings_.size();
}

std::string to_utf8(const std::u16string& s) {
    std::string out;
    for (char16_t c : s) {
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
        } else if (c < 0x800) {
            out.push_back(static_cast<char>(0xc0 | (c >> 6)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        } else {
            out.push_back(static_cast<char>(0xe0 | (c >> 12)));
            out.push_back(static_cast<char>(0x80 | ((c >> 6) & 0x3f)));
            out.push_back(static_cast<char>(0x80 | (c & 0x3f)));
        }
    }
    return out;
}

}  // namespace nfsu::frontend
