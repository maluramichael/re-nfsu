#pragma once
// Spielerprofile ("USER PROFILE"): Namensliste und je Profil ein Karrierestand. Reine Logik ohne Grafik.
// Regeln nach dem Original (Adressen wie im Dekompilat bei Caliko06, census/ghidra, und tools/re/save.py):
//   ProfileList::Load 0x41d140 / Touch 0x41d2a0: die Liste führt den zuletzt benutzten Namen zuerst.
//   Profile::CreateNew 0x41cf40 und Load 0x41d030 sichern zuerst das laufende Profil, Profile::Delete 0x41dd60.
//   Höchstens 30 Profile (Screen_MU_UG_NewOrLoad_PC2, 0x4187b0), Namen höchstens 12 Zeichen (0x417700) aus
//   Buchstaben und Ziffern (TextEntry_HandleChar 0x411340), Groß und klein zählt nicht (0x418330).
// Per profile the original also keeps the options (.opt, .cfg) and eight save games with name and date (.ugd: check
// 0x41d0d0, write 0x41d8a0, read 0x41da40, name and date 0x41db70). A save game holds the career only, not the options.
// Eigene Dateien statt der .ugd/.usr des Originals: profiles.txt (ein Name je Zeile) und profile-<Name>.txt
// (Career::save) in einem eigenen Ordner. Der Vorsatz "profile-" hält auch Namen wie NUL oder CON fern von den
// Gerätenamen von Windows. Next to it profile-<Name>.ini (config/profile_options.h) and profile-<Name>-save-<N>.txt.
// Der Ordner des Originals (Application Data) wird nie angefasst.
#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "config/profile_options.h"

namespace nfsu {

class Career;

constexpr size_t kProfileNameLength = 12;
constexpr size_t kProfileLimit = 30;

// Save games of one profile (PC_LoadSave.fng) and the length of their names (text entry 0x416f40).
constexpr int kSaveSlots = 8;
constexpr size_t kSaveNameLength = 18;
struct SaveSlot {
    std::string name;
    std::string date;
};

bool valid_profile_name(const std::string& name);

enum class ProfileCreated { Ok, Full, Exists, Invalid, Failed };

class Profiles {
public:
    // folder: Liste und Spielstände, wird beim ersten Profil angelegt. old_save: Spielstand aus der Zeit ohne
    // Profile (leer: keiner); das allererste Profil übernimmt eine Kopie davon, die Datei selbst bleibt liegen.
    explicit Profiles(std::string folder, std::string old_save = {});

    const std::vector<std::string>& names() const { return names_; }  // zuletzt benutzt zuerst
    const std::string& current() const { return current_; }           // leer: noch keins gewählt
    bool contains(const std::string& name) const;

    // Neues Profil, wird das laufende; career bekommt seinen Stand (leer oder der übernommene).
    ProfileCreated create(const std::string& name, Career& career);
    // Profil laden: career bekommt seinen Stand. false: Name unbekannt (career bleibt).
    bool select(const std::string& name, Career& career);
    // Profil und Spielstand löschen. false: ging nicht.
    bool remove(const std::string& name);
    // Stand des laufenden Profils schreiben. false ohne Profil oder bei einem Schreibfehler.
    bool save(const Career& career) const;

    // Options of the running profile. set_ini_options: the values of nfsu.ini, which a profile without its own file
    // gets; without the call (hidden runs) the built-in defaults count.
    void set_ini_options(const GameOptions& ini) { ini_ = ini; }
    const GameOptions& options() const { return options_.options; }
    bool save_options(const GameOptions& options);

    // Save games of the running profile, slot 0..kSaveSlots-1. nullopt: empty or not readable.
    std::optional<SaveSlot> slot(int index) const;
    bool slot_used(int index) const;  // a file is there, readable or not
    bool write_slot(int index, const std::string& name, const Career& career) const;
    // false: career stays as it is.
    bool read_slot(int index, Career& career) const;

    std::string save_path(const std::string& name) const;
    std::string options_path(const std::string& name) const;
    std::string slot_path(const std::string& name, int index) const;

private:
    size_t find(const std::string& name) const;  // names_.size(): nicht da
    bool write_list() const;
    void read_career(const std::string& name, Career& career) const;

    void read_options(const std::string& name);

    std::string folder_;
    std::string old_save_;
    std::vector<std::string> names_;
    std::string current_;
    std::optional<GameOptions> ini_;
    ProfileOptions options_;
};

}  // namespace nfsu
