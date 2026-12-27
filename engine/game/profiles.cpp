#include "game/profiles.h"

#include <algorithm>
#include <ctime>
#include <optional>
#include <sstream>

#include "core/file.h"
#include "core/log.h"
#include "game/career.h"

namespace nfsu {
namespace {

constexpr const char* kList = "profiles.txt";
constexpr const char* kSlotHeader = "nfsu-save 1";

char upper(char c) {
    return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c;
}

bool same_name(const std::string& a, const std::string& b) {
    return a.size() == b.size() &&
           std::equal(a.begin(), a.end(), b.begin(), [](char x, char y) { return upper(x) == upper(y); });
}

bool read_text(const std::string& path, std::string& out) {
    const std::optional<std::string> text = read_text_file(path);
    if (!text) return false;
    out = *text;
    return true;
}

// Erst daneben schreiben, dann tauschen: ein Absturz mitten im Schreiben lässt den alten Stand stehen.
bool write_text(const std::string& path, const std::string& text) {
    const std::string next = path + ".tmp";
    if (!write_text_file(next, text)) return false;
    return replace_file(next, path);
}

// "2026-12-27 13:05" on the player's clock.
std::string date_and_time() {
    const std::time_t now = std::time(nullptr);
    char buf[32] = {};
    // NOLINTNEXTLINE(concurrency-mt-unsafe): only the main thread asks for the time
    if (const std::tm* t = std::localtime(&now)) std::strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M", t);
    return buf;
}

// Header, name and date, one per line; the rest is Career::save().
bool split_slot(const std::string& text, SaveSlot& slot, std::string& career) {
    std::istringstream in(text);
    std::string header;
    if (!std::getline(in, header) || header != kSlotHeader) return false;
    if (!std::getline(in, slot.name) || !std::getline(in, slot.date) || slot.name.empty()) return false;
    const std::streamoff at = in.tellg();
    if (at < 0) return false;
    career = text.substr(size_t(at));
    return true;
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

std::string Profiles::options_path(const std::string& name) const {
    return path_join(folder_, "profile-" + name + ".ini");
}

std::string Profiles::slot_path(const std::string& name, int index) const {
    return path_join(folder_, "profile-" + name + "-save-" + std::to_string(index + 1) + ".txt");
}

void Profiles::read_options(const std::string& name) {
    std::string text;
    read_text(options_path(name), text);
    options_ = parse_profile_options(text, ini_ ? &*ini_ : nullptr);
}

bool Profiles::save_options(const GameOptions& options) {
    if (current_.empty()) return false;
    options_.options = options;
    const std::string path = options_path(current_);
    const bool ok = write_text(path, format_profile_options(options_));
    if (!ok) log_line("Options: cannot write %s", path.c_str());
    return ok;
}

std::optional<SaveSlot> Profiles::slot(int index) const {
    std::string text, career;
    SaveSlot s;
    if (current_.empty() || !read_text(slot_path(current_, index), text) || !split_slot(text, s, career))
        return std::nullopt;
    return s;
}

bool Profiles::slot_used(int index) const {
    return !current_.empty() && file_exists(slot_path(current_, index));
}

bool Profiles::write_slot(int index, const std::string& name, const Career& career) const {
    if (current_.empty() || index < 0 || index >= kSaveSlots || name.empty()) return false;
    const std::string path = slot_path(current_, index);
    const bool ok =
        write_text(path, std::string(kSlotHeader) + "\n" + name + "\n" + date_and_time() + "\n" + career.save());
    log_line("Save game: %s %s", ok ? "written to" : "cannot write", path.c_str());
    return ok;
}

bool Profiles::read_slot(int index, Career& career) const {
    std::string text, body;
    SaveSlot s;
    Career loaded = career;
    loaded.reset();
    const bool ok = !current_.empty() && read_text(slot_path(current_, index), text) && split_slot(text, s, body) &&
                    loaded.load(body);
    log_line("Save game %d of %s: %s", index + 1, current_.c_str(), ok ? "loaded" : "not usable");
    if (ok) career = std::move(loaded);
    return ok;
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
    const bool kept = copy_file(path, path + ".bad", true);
    log_line("Profil %s: Spielstand unbrauchbar (Version oder Prüfsumme)%s", name.c_str(),
             kept ? ", Kopie mit .bad" : "");
}

ProfileCreated Profiles::create(const std::string& name, Career& career) {
    // Reihenfolge des Originals: erst die Höchstzahl, dann der doppelte Name (0x4187a4..0x418815).
    if (names_.size() >= kProfileLimit) return ProfileCreated::Full;
    if (contains(name)) return ProfileCreated::Exists;
    if (!valid_profile_name(name)) return ProfileCreated::Invalid;
    make_directory(folder_);
    const std::string path = save_path(name);
    // Eine schon vorhandene Datei (Liste von Hand gelöscht) wird weder überschrieben noch ersetzt.
    if (!file_exists(path_join(folder_, kList)) && !old_save_.empty() && file_exists(old_save_) && !file_exists(path)) {
        if (!copy_file(old_save_, path, false)) {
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
    read_options(name);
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
    read_options(current_);
    log_line("Profil %s geladen", current_.c_str());
    return true;
}

bool Profiles::remove(const std::string& name) {
    const size_t at = find(name);
    if (at >= names_.size()) return false;
    const std::string stored = names_[at];
    const std::string path = save_path(stored);
    // The options and the save games go too (0x41dd60), first: what stays of a failed delete is still a profile.
    std::vector<std::string> files = {options_path(stored)};
    for (int i = 0; i < kSaveSlots; ++i) files.push_back(slot_path(stored, i));
    files.push_back(path);
    for (const std::string& f : files)
        if (file_exists(f) && !remove_file(f)) return false;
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
