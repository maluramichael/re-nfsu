#pragma once
// Kleine Helfer für Bildschirme, die ihre Texte im Code setzen: Objekte über ihren Namen ansprechen.
#include <initializer_list>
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

// Blendet alle Objekte aus, deren Name so beginnt.
inline void hide_prefixed(PackagePlayer& p, const std::string& prefix) {
    const std::vector<FengObject>& objs = p.package().objects;
    for (size_t i = 0; i < objs.size(); ++i)
        if (objs[i].name.compare(0, prefix.size(), prefix) == 0) p.set_visible(int(i), false);
}

// Hands a message on to the objects named in the responses of kind 1, which PackagePlayer does not evaluate itself.
inline void forward_message(PackagePlayer& p, int object, uint32_t message) {
    if (object < 0) return;
    for (const MessageHandler& h : p.package().objects[size_t(object)].handlers) {
        if (h.message != message) continue;
        for (const Response& r : h.responses) {
            const int target = r.kind == 1 ? p.package().find_guid(r.target) : -1;
            if (target >= 0) p.send(target, r.param);
        }
    }
}

// PC_menubar.fng holds every button of every screen: keep only those whose names start like this (0x4e6ac0).
inline void show_menubar_buttons(PackagePlayer& bar, std::initializer_list<const char*> prefixes) {
    const std::vector<FengObject>& objs = bar.package().objects;
    for (size_t i = 0; i < objs.size(); ++i) {
        bool wanted = false;
        for (const char* p : prefixes) wanted = wanted || objs[i].name.rfind(p, 0) == 0;
        if (objs[i].parent < 0 && !wanted) bar.set_visible(int(i), false);
    }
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

}  // namespace nfsu::frontend
