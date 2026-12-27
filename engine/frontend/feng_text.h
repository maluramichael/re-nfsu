#pragma once
// Kleine Helfer für Bildschirme, die ihre Texte im Code setzen: Objekte über ihren Namen ansprechen.
#include <optional>
#include <string>

#include "core/hash.h"
#include "frontend/feng_hash.h"
#include "frontend/feng_player.h"
#include "frontend/language.h"

namespace nfsu::frontend {

inline std::u16string widen(const std::string& s) {
    return std::u16string(s.begin(), s.end());
}

inline int find_named(const PackagePlayer& p, const std::string& name) {
    return p.package().find_object(feng_hash(name));
}

inline void set_named_text(PackagePlayer& p, const std::string& name, const std::u16string& text) {
    const int o = find_named(p, name);
    if (o >= 0) p.set_text(o, text);
}
inline void set_named_text(PackagePlayer& p, const std::string& name, const std::string& text) {
    set_named_text(p, name, widen(text));
}

inline void show_named(PackagePlayer& p, const std::string& name, bool visible) {
    const int o = find_named(p, name);
    if (o >= 0) p.set_visible(o, visible);
}

inline void hide_named(PackagePlayer& p, const std::string& name) {
    p.set_visible(find_named(p, name), false);
}

// Blendet alle Objekte aus, deren Name so beginnt.
inline void hide_prefixed(PackagePlayer& p, const std::string& prefix) {
    const std::vector<FengObject>& objs = p.package().objects;
    for (size_t i = 0; i < objs.size(); ++i)
        if (objs[i].name.compare(0, prefix.size(), prefix) == 0) p.set_visible(int(i), false);
}

// Geldbetrag für ein FEng-Textobjekt: "$$" ist das Dollarzeichen, ein einzelnes "$" beendet die Ausgabe (dort steht
// im Spiel ein Tastensymbol).
inline std::u16string money(int amount) {
    return widen("$$" + std::to_string(amount));
}

// Sprachtext nach Labelname, sonst der Name selbst.
inline std::u16string language_label(const LanguageTable& language, const std::string& name) {
    if (const std::u16string* s = language.find(string_hash(name))) return *s;
    return widen(name);
}

// Sprachtext nach Hash, sonst der englische Wortlaut.
inline std::u16string language_text(const LanguageTable& language, uint32_t hash, const char16_t* english) {
    if (const std::u16string* s = language.find(hash)) return *s;
    return english;
}

// Money on GarageMain.fng, on every screen above it while a career runs (0x4b09ed), else hidden. format: bank_format().
inline std::u16string bank_format(const LanguageTable& language) {
    return language_text(language, 0x0013c45e, u"Bank: %s");
}
inline void show_bank(PackagePlayer& garage, std::u16string format, std::optional<float> cash) {
    show_named(garage, "cashola", cash.has_value());
    if (!cash) return;
    if (const size_t at = format.find(u"%s"); at != std::u16string::npos) format.replace(at, 2, money(int(*cash)));
    set_named_text(garage, "cashola", format);
}

}  // namespace nfsu::frontend
