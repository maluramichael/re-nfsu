#include "config/profile_options.h"

#include <sstream>
#include <vector>

#include "config/settings.h"

namespace nfsu {
namespace {

constexpr char kIniPrefix[] = "ini.";
constexpr size_t kIniPrefixLength = sizeof(kIniPrefix) - 1;

// Every key of the OPTIONS menu, with the song list, which is not an option field.
std::vector<std::string> option_keys() {
    std::vector<std::string> keys;
    for (const OptionField& f : option_fields()) keys.emplace_back(f.key);
    keys.emplace_back(kSongsKey);
    return keys;
}

}  // namespace

std::string format_profile_options(const ProfileOptions& p) {
    std::string out = "# Options of one player profile. ini.*: nfsu.ini when they were saved.\n";
    for (const std::string& k : option_keys()) out += k + " = " + option_value(p.options, k) + "\n";
    for (const std::string& k : option_keys()) out += kIniPrefix + k + " = " + option_value(p.ini, k) + "\n";
    return out;
}

ProfileOptions parse_profile_options(const std::string& text, const GameOptions* ini) {
    ProfileOptions p;
    if (ini) p.options = p.ini = *ini;
    std::istringstream in(text);
    std::string line, key, value;
    while (std::getline(in, line)) {
        if (!split_setting_line(line, key, value)) continue;
        if (key.compare(0, kIniPrefixLength, kIniPrefix) == 0)
            set_option(p.ini, key.substr(kIniPrefixLength), value);
        else
            set_option(p.options, key, value);
    }
    if (!ini) return p;
    // The controls of a player go together: a key belongs to one action only, a mix of both tables could give it to
    // two.
    bool first = false, second = false;
    for (const std::string& k : option_keys()) {
        const std::string now = option_value(*ini, k);
        if (now == option_value(p.ini, k)) continue;
        if (is_binding_key(k))
            (k.compare(0, 6, "bind2_") == 0 ? second : first) = true;
        else
            set_option(p.options, k, now);
    }
    if (first) p.options.bindings = ini->bindings, p.options.menu_key = ini->menu_key;
    if (second) p.options.second_bindings = ini->second_bindings;
    if (first != second)  // the menu key of one side can be an action of the other
        for (const int slot : {0, 1}) set_binding_key(p.options, "bind_menu", slot, p.options.menu_key.keys[slot]);
    p.ini = *ini;
    return p;
}

}  // namespace nfsu
