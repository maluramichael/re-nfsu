#include "config/profile_options.h"

#include <sstream>

#include "config/settings.h"

namespace nfsu {
namespace {

const std::string kIniPrefix = "ini.";

bool is_binding(const OptionField& f) {
    return !*f.choices;
}

}  // namespace

std::string format_profile_options(const ProfileOptions& p) {
    std::string out = "# Options of one player profile. ini.*: nfsu.ini when they were saved.\n";
    for (const OptionField& f : option_fields()) out += f.key + (" = " + option_value(p.options, f.key)) + "\n";
    for (const OptionField& f : option_fields())
        out += kIniPrefix + f.key + " = " + option_value(p.ini, f.key) + "\n";
    return out;
}

ProfileOptions parse_profile_options(const std::string& text, const GameOptions* ini) {
    ProfileOptions p;
    if (ini) p.options = p.ini = *ini;
    std::istringstream in(text);
    std::string line, key, value;
    while (std::getline(in, line)) {
        if (!split_setting_line(line, key, value)) continue;
        if (key.compare(0, kIniPrefix.size(), kIniPrefix) == 0)
            set_option(p.ini, key.substr(kIniPrefix.size()), value);
        else
            set_option(p.options, key, value);
    }
    if (!ini) return p;
    // The controls go together: a key belongs to one action only, a mix of both tables could give it to two.
    bool controls = false;
    for (const OptionField& f : option_fields()) {
        const std::string now = option_value(*ini, f.key);
        if (now == option_value(p.ini, f.key)) continue;
        if (is_binding(f))
            controls = true;
        else
            set_option(p.options, f.key, now);
    }
    if (controls) p.options.bindings = ini->bindings, p.options.menu_key = ini->menu_key;
    p.ini = *ini;
    return p;
}

}  // namespace nfsu
