#include "game/decal_brands.h"

#include <algorithm>
#include <vector>

#include "core/hash.h"

namespace nfsu {
namespace {

// The words of a name in capitals, without punctuation and without what stands in brackets.
std::vector<std::string> name_words(const std::string& name) {
    std::vector<std::string> words;
    std::string word;
    for (const char c : name + " ") {
        if (c == '(') break;
        if (c == ' ') {
            if (!word.empty()) words.push_back(word);
            word.clear();
        } else if (c >= 'a' && c <= 'z') {
            word += static_cast<char>(c - 'a' + 'A');
        } else if (c != '.' && c != '&' && c != '\'') {
            word += c;
        }
    }
    if (!word.empty()) words.push_back(word);
    return words;
}

std::string joined(const std::vector<std::string>& words) {
    std::string out;
    for (const std::string& w : words) out += w;
    return out;
}

// What the game may call a brand with this name.
std::vector<std::string> short_names(const std::vector<std::string>& words) {
    if (words.empty()) return {};
    const std::string all = joined(words);
    std::vector<std::string> out{all, words[0]};
    if (words.size() > 1) out.insert(out.end(), {words[0] + words[1], words[0] + words[1][0]});
    if (all.back() == 'S') out.push_back(all.substr(0, all.size() - 1));
    return out;
}

}  // namespace

std::string decal_brand_key(const CarPart& decal) {
    std::vector<std::string> names = short_names(name_words(decal.name));
    // These two do not follow from "H&R SPRINGS" and "NITROUS EXPRESS".
    names.insert(names.end(), {"HNR", "NX"});
    const auto it = std::find_if(names.begin(), names.end(),
                                 [&](const std::string& n) { return string_hash(n) == decal.brand_hash; });
    return it == names.end() ? std::string() : *it;
}

uint32_t decal_brand_named(const CarPartDatabase& parts, const std::string& name) {
    const std::vector<std::string> words = name_words(name);
    const std::vector<std::string> names = short_names(words);
    uint32_t by_hash = 0;
    for (const CarPart& p : parts.parts()) {
        if (p.slot != uint8_t(CarSlot::Decal)) continue;
        if (name_words(p.name) == words) return p.brand_hash;
        if (!by_hash && std::any_of(names.begin(), names.end(),
                                    [&](const std::string& n) { return string_hash(n) == p.brand_hash; }))
            by_hash = p.brand_hash;
    }
    return by_hash;
}

}  // namespace nfsu
