#include "frontend/song_text.h"

#include <cstdint>
#include <iterator>

#include "frontend/feng_hash.h"
#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {

constexpr char16_t kUnknown = u'?';
constexpr size_t kLongest = 200;  // no field shows more characters

// The next character of a UTF-8 text. Broken bytes and characters above 0xffff come back as kUnknown.
char16_t next_character(const std::string& s, size_t& at) {
    const auto byte = [&s](size_t i) { return i < s.size() ? static_cast<unsigned char>(s[i]) : 0u; };
    const uint32_t first = byte(at++);
    if (first < 0x80) return char16_t(first);
    const size_t more = first >= 0xf0 ? 3 : first >= 0xe0 ? 2 : first >= 0xc0 ? 1 : 0;
    uint32_t code = more == 0 ? 0 : first & (0x3fu >> more);
    for (size_t i = 0; i < more; ++i) {
        if ((byte(at) & 0xc0) != 0x80) return kUnknown;
        code = code << 6 | (byte(at++) & 0x3f);
    }
    return more == 0 || code > 0xffff ? kUnknown : char16_t(code);
}

// An accent that follows its letter (file names of macOS), for the letters of Latin-1. 0: no such letter.
char16_t with_accent(char16_t letter, char16_t accent) {
    constexpr struct {
        char16_t accent;
        const char16_t* letters;
        const char16_t* composed;
    } kAccents[] = {
        {0x300, u"AEIOUaeiou", u"\u00c0\u00c8\u00cc\u00d2\u00d9\u00e0\u00e8\u00ec\u00f2\u00f9"},
        {0x301, u"AEIOUYaeiouy", u"\u00c1\u00c9\u00cd\u00d3\u00da\u00dd\u00e1\u00e9\u00ed\u00f3\u00fa\u00fd"},
        {0x302, u"AEIOUaeiou", u"\u00c2\u00ca\u00ce\u00d4\u00db\u00e2\u00ea\u00ee\u00f4\u00fb"},
        {0x303, u"ANOano", u"\u00c3\u00d1\u00d5\u00e3\u00f1\u00f5"},
        {0x308, u"AEIOUaeiouy", u"\u00c4\u00cb\u00cf\u00d6\u00dc\u00e4\u00eb\u00ef\u00f6\u00fc\u00ff"},
        {0x30a, u"Aa", u"\u00c5\u00e5"},
        {0x327, u"Cc", u"\u00c7\u00e7"},
    };
    for (const auto& row : kAccents) {
        if (row.accent != accent) continue;
        const size_t at = std::u16string_view(row.letters).find(letter);
        return at == std::u16string_view::npos ? char16_t(0) : row.composed[at];
    }
    return 0;
}

bool is_accent(char16_t c) {
    return c >= 0x300 && c < 0x370;
}

bool is_invisible(char16_t c) {
    return (c >= 0x200b && c <= 0x200f) || c == 0xfeff;
}

// What stands in for a character the font does not have.
char16_t stand_in(char16_t c) {
    constexpr char16_t kFirst = 0x100;  // Latin Extended-A without its accents
    constexpr char kLetters[] =
        "AaAaAaCcCcCcCcDdDdEeEeEeEeEeGgGgGgGgHhHhIiIiIiIiIiIiJjKkkLlLlLlL"
        "lLlNnNnNnnNnOoOoOoOoRrRrRrSsSsSsSsTtTtTtUuUuUuUuUuUuWwYyYZzZzZzs";
    static_assert(std::size(kLetters) == 0x80 + 1, "one letter for each character up to 0x17f");
    if (c >= kFirst && c < kFirst + 0x80) return char16_t(kLetters[c - kFirst]);
    if (c >= 0x2010 && c <= 0x2015) return u'-';
    if (c >= 0x2018 && c <= 0x201b) return u'\'';
    if (c >= 0x201c && c <= 0x201f) return u'"';
    if (c < 0x20 || c == 0xa0 || (c >= 0x2000 && c <= 0x200a) || c == 0x3000) return u' ';
    return kUnknown;
}

std::u16string readable(const std::string& utf8, const Font& font) {
    std::u16string out;
    for (size_t at = 0; at < utf8.size() && out.size() < kLongest;) {
        const char16_t c = next_character(utf8, at);
        if (is_invisible(c)) continue;
        if (is_accent(c)) {
            const char16_t composed = out.empty() ? char16_t(0) : with_accent(out.back(), c);
            if (composed && font.find(composed)) out.back() = composed;
        } else {
            out += font.find(c) && c >= 0x20 ? c : stand_in(c);
        }
    }
    return out;
}

// '$' ends a text object and '^' breaks its line.
std::u16string escaped(const std::u16string& text) {
    std::u16string out;
    for (const char16_t c : text) {
        if (c == u'$') out += c;
        out += c == u'^' ? u' ' : c;
    }
    return out;
}

}  // namespace

std::u16string fit_text(const std::string& utf8, const Font& font, float width) {
    std::u16string text = readable(utf8, font);
    if (font.line_width(text) > width) {
        const std::u16string end = text.back() == u'"' ? u"...\"" : u"...";
        const auto loose = [](char16_t c) { return c == u' ' || c == u'.'; };
        while (!text.empty() && (loose(text.back()) || font.line_width(text + end) > width)) text.pop_back();
        text += end;
    }
    return escaped(text);
}

SongText song_text(const SongName& name, const std::vector<Font>& fonts, const SongFields& fields) {
    const Font* const font = name.file.empty() ? nullptr : find_font(fonts, feng_hash("CONDUITMDITC_TT21I"));
    if (!font) return {widen(name.title), widen(name.artist), widen(name.album), name.file};
    return {fit_text(name.title, *font, fields.title), fit_text(name.artist, *font, fields.artist), {}, name.file};
}

}  // namespace nfsu::frontend
