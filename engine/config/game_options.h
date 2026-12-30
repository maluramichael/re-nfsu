#pragma once
// Die Einstellungen aus dem OPTIONS-Menü des Spiels (Ton, Kamera, Wagen, Anzeige im Rennen, Steuerung). Reine
// Daten. Jede hat einen Schlüssel in nfsu.ini; option_fields() ist die eine Liste dazu, aus der config/settings
// liest und schreibt und der Launcher seine Felder baut.
// Rubriken, Wertebereiche und Vorgaben aus Screen_MU_Options_PC (Speed.exe 0x4ce760 ff.), Fundstellen in
// docs/frontend/optionen-und-pause.md, Abschnitt Optionen.
#include <array>
#include <string>
#include <vector>

#include "config/bindings.h"
#include "core/song_list.h"

namespace nfsu {

// Die sechs Regler der Rubrik AUDIO in ihrer Reihenfolge (0x4d2610..0x4d26b5).
enum class VolumeKind { Master, Speech, Music, Effects, Car, Tire, Count };
constexpr size_t kVolumeCount = static_cast<size_t>(VolumeKind::Count);
constexpr int kVolumeSteps = 10;  // 0..1 in Schritten von 0,1 auf zehn Balken

// Werte des Spiels für die Streckenkarte ([0x7588dc], 0x4d04b0).
enum class TrackMapMode : int { ThreeD = 1, TwoD = 3, Off = 6 };

// "Split Time": the time the player is compared with ([0x7588d4], texts at 0x4d69c0).
enum class SplitTimeMode : int { RaceLeader = 0, LapRecord = 1, BestLap = 2, LastLap = 3, Off = 4 };

// Sprungkamera: 0..255 in Schritten von 64 ([0x758941]), 0 = aus, 128 = Vorgabe.
constexpr int kJumpCameraMax = 255;
constexpr int kJumpCameraStep = 64;
constexpr int kDriveCameras = 3;  // Far, Close, Bumper Cam

struct GameOptions {
    std::array<int, kVolumeCount> volume{9, 9, 9, 9, 9, 9};  // 0..10, im Abbild alle 0,9
    bool manual_transmission = false;
    // Car "Stability Control" [0x758964] and, in drag, "Shift Assist" (0x4be9a0): on is how the car drives by default.
    bool stability_control = true;
    bool shift_assist = true;
    // Car "Damage" in the pause menu of a drag race [0x78a336]: glass that breaks when a car is totaled. On by default
    // is a guess, the start value of the original was not found.
    bool drag_damage = true;
    // Own addition: the smashed lamps of a totaled car stop glowing. In the original they glow on.
    bool drag_dark_lamps = false;
    // Controller "Vibration": vibration of a pad and force feedback of a wheel.
    bool vibration = true;
    bool speed_in_mph = false;
    TrackMapMode track_map = TrackMapMode::ThreeD;
    int drive_camera = 0;  // 0 Far, 1 Close, 2 Bumper Cam (CameraPov 0..2)
    int jump_camera = 128;
    // Two things of the drag that are in the files of the original but never on the screen (docs/module-drag.md).
    bool drag_cameras = false;     // the cameras of the track (scene/drag_camera.h)
    bool drag_track_line = false;  // line with the cars from start to finish (hud/hud_drag.cpp)
    // Gauges of the race, from Setup Player HUD (hud_setup_screen.h) and the pause menu. The original starts with all
    // of them on and the race leader as split time (0x4a9dd0).
    bool hud_gauges = true;
    bool hud_position = true;
    bool hud_leader_board = true;
    bool hud_lap_info = true;
    bool hud_score = true;  // style points
    SplitTimeMode split_time = SplitTimeMode::RaceLeader;
    // Display "Rearview Mirror" [0x7588c4]: off in the original until the player switches it on.
    bool hud_mirror = false;
    SongList songs;          // EA GAMES TRAX, keys trax_play and kSongsKey
    OwnSongModes own_songs;  // the same screen for the songs of the music folder, key kOwnSongsKey
    ControlBindings bindings = default_bindings();
    ControlBindings second_bindings = default_second_bindings();  // player 2 in split screen, keys bind2_*
    // Taste des internen Menüs (docs/module-menu.md), kein Teil der Belegung des Originals; Vorgabe F10 (0x79).
    ActionBinding menu_key{{0x79, 0}, {}};

    // Stellung eines Reglers 0..1. Wirksam ist Gesamtregler mal Regler (0x5a4d13), das rechnet der Mischer.
    float slider(VolumeKind kind) const { return float(volume[static_cast<size_t>(kind)]) / kVolumeSteps; }
};

// Songs in play order with their switch (core/song_list.h). Not an option field: it has no list of choices.
constexpr const char* kSongsKey = "trax_songs";
// Switch of each song of the music folder that is not on All, by file name. Not an option field either.
constexpr const char* kOwnSongsKey = "own_songs";

struct OptionField {
    const char* key;      // Schlüssel in nfsu.ini
    const char* label;    // Beschriftung im Launcher (englisch)
    const char* choices;  // erlaubte Werte mit '|' getrennt; leer: Belegungszeile (config/bindings.h)
};

const std::vector<OptionField>& option_fields();
const OptionField* find_option_field(const std::string& key);

// bind_* of player 1, bind2_* of player 2 and bind_menu.
bool is_binding_key(const std::string& key);
// The key that opens the internal menu: no action of the game may have it.
bool is_menu_key(const GameOptions& o, int virtual_key);
// Key in place slot (0, 1) of a binding key. As ControlBindings::bind_key: the key becomes free elsewhere, for the same
// player; only the key of the menu cannot be taken away (false). Also false for a key that is no binding.
bool set_binding_key(GameOptions& o, const std::string& key, int slot, int virtual_key);
// Takes the keys of the menu away from the actions of both players, after a whole table of bindings was replaced.
void free_menu_keys(GameOptions& o);
int binding_key(const GameOptions& o, const std::string& key, int slot);  // 0: frei oder kein Belegungsschlüssel

// Wert eines Schlüssels als Text, leer bei unbekanntem Schlüssel.
std::string option_value(const GameOptions& o, const std::string& key);
// false bei unbekanntem Schlüssel oder ungültigem Wert (o bleibt dann unverändert).
bool set_option(GameOptions& o, const std::string& key, const std::string& value);

}  // namespace nfsu
