#include "game/profiles.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <sstream>

#include "core/file.h"
#include "core/log.h"
#include "game/career.h"

namespace nfsu {
namespace {

constexpr const char* kList = "profiles.txt";

char upper(char c) {
    return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
}

bool same_name(const std::string& a, const std::string& b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return upper(x) == upper(y); });
}

bool read_text(const std::string& path, std::string& out) {
    std::ifstream f(path, std::ios::binary);
    if (!f) return false;
    std::ostringstream text;
    text << f.rdbuf();
    out = text.str();
    return true;
}

// Erst daneben schreiben, dann tauschen: ein Absturz mitten im Schreiben lässt den alten Stand stehen.
bool write_text(const std::string& path, const std::string& text) {
    const std::string next = path + ".tmp";
    {
        std::ofstream f(next, std::ios::binary | std::ios::trunc);
        f << text;
        f.close();
        if (!f) return false;
    }
    return MoveFileExA(next.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
}

}  // namespace

bool valid_profile_name(const std::string& name) {
    if (name.empty() || name.size() > kProfileNameLength) return false;
    return std::all_of(name.begin(), name.end(),
                       [](char c) { return (c >= '0' && c <= '9') || (upper(c) >= 'A' && upper(c) <= 'Z'); });
}

Profiles::Profiles(std::string folder, std::string old_save)
    : folder_(std::move(folder)), old_save_(std::move(old_save)) {
    std::string text;
    if (!read_text(path_join(folder_, kList), text)) return;
    std::istringstream in(text);
    std::string line;
    while (std::getline(in, line)) {
        while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.pop_back();
        if (valid_profile_name(line) && !contains(line) && names_.size() < kProfileLimit) names_.push_back(line);
    }
}

size_t Profiles::find(const std::string& name) const {
    size_t i = 0;
    while (i < names_.size() && !same_name(names_[i], name)) ++i;
    return i;
}

bool Profiles::contains(const std::string& name) const {
    return find(name) < names_.size();
}

std::string Profiles::save_path(const std::string& name) const {
    return path_join(folder_, "profile-" + name + ".txt");
}

bool Profiles::write_list() const {
    std::string text;
    for (const std::string& n : names_) text += n + "\n";
    return write_text(path_join(folder_, kList), text);
}

void Profiles::read_career(const std::string& name, Career& career) const {
    career.reset();
    const std::string path = save_path(name);
    std::string text;
    if (!read_text(path, text)) return;
    if (career.load(text)) return;
    // Der nächste Speichervorgang überschreibt die Datei: vorher eine Kopie beiseitelegen.
    career.reset();
    const bool kept = CopyFileA(path.c_str(), (path + ".bad").c_str(), FALSE) != 0;
    log_line("Profil %s: Spielstand unbrauchbar (Version oder Prüfsumme)%s", name.c_str(),
             kept ? ", Kopie mit .bad" : "");
}

ProfileCreated Profiles::create(const std::string& name, Career& career) {
    // Reihenfolge des Originals: erst die Höchstzahl, dann der doppelte Name (0x4187a4..0x418815).
    if (names_.size() >= kProfileLimit) return ProfileCreated::Full;
    if (contains(name)) return ProfileCreated::Exists;
    if (!valid_profile_name(name)) return ProfileCreated::Invalid;
    CreateDirectoryA(folder_.c_str(), nullptr);
    const std::string path = save_path(name);
    // Eine schon vorhandene Datei (Liste von Hand gelöscht) wird weder überschrieben noch ersetzt.
    if (!file_exists(path_join(folder_, kList)) && !old_save_.empty() && file_exists(old_save_) && !file_exists(path)) {
        if (!CopyFileA(old_save_.c_str(), path.c_str(), TRUE)) {
            log_line("Profil %s: Spielstand %s nicht kopierbar", name.c_str(), old_save_.c_str());
            return ProfileCreated::Failed;
        }
        log_line("Profil %s: übernimmt den Spielstand %s (die Datei bleibt)", name.c_str(), old_save_.c_str());
    }
    names_.insert(names_.begin(), name);
    if (!write_list()) {
        names_.erase(names_.begin());
        log_line("Profil %s: %s nicht schreibbar", name.c_str(), folder_.c_str());
        return ProfileCreated::Failed;
    }
    current_ = name;
    read_career(name, career);
    log_line("Profil %s angelegt", name.c_str());
    return ProfileCreated::Ok;
}

bool Profiles::select(const std::string& name, Career& career) {
    const size_t at = find(name);
    if (at >= names_.size()) return false;
    std::rotate(names_.begin(), names_.begin() + at, names_.begin() + at + 1);
    if (!write_list()) log_line("Profil: Reihenfolge nicht gespeichert (%s)", folder_.c_str());
    current_ = names_.front();
    read_career(current_, career);
    log_line("Profil %s geladen", current_.c_str());
    return true;
}

bool Profiles::remove(const std::string& name) {
    const size_t at = find(name);
    if (at >= names_.size()) return false;
    const std::string stored = names_[at];
    const std::string path = save_path(stored);
    if (file_exists(path) && !DeleteFileA(path.c_str())) return false;
    names_.erase(names_.begin() + at);
    if (same_name(current_, stored)) current_.clear();
    log_line("Profil %s gelöscht", stored.c_str());
    return write_list();
}

bool Profiles::save(const Career& career) const {
    if (current_.empty()) return false;
    const std::string path = save_path(current_);
    const bool ok = write_text(path, career.save());
    log_line("Karriere: %s %s", ok ? "gespeichert in" : "nicht schreibbar:", path.c_str());
    return ok;
}

}  // namespace nfsu
