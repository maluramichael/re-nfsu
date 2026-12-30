#pragma once
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "core/bytes.h"

// FEng-Pakete (.fng) des Frontends. Format nach den Ladern in Speed.exe (Ghidra-Dekompilat bei Caliko06,
// census/ghidra/decomp_0x4a6800_0x54c000.c) und den Daten in FrontEnd/FrontB.lzc:
//   Chunk 0x30203: rohe .fng-Datei; Chunk 0x30210: u32 Paket-Hash, dann die .fng als JDLZ-Strom
//   (Caliko06 assets.md Tabelle "Chunk ids", gameflow.md Abschnitt 4).
//   .fng: u32 0xe76e4546, u32 Größe, dann Unterchunks {u32 Kennung, u32 Größe, Daten}:
//     'PkHd' Kopf (Version >= 0x20000, Name ab +0x18), 'TypS' Typ -> Datengröße, 'ResC' (RsNm Namen, RsRq
//     Anforderungen), 'ObjC' Objekte ('Butn' Anzahl Knöpfe, je Objekt 'FObj' mit 'ObjD', 'Scrp', 'MsgR').
//   In 'ObjD', 'Scrp' und 'MsgR' stehen kurze Felder {u16 Kennung, u16 Länge, Daten}.
namespace nfsu::frontend {

// Objekttypen (Fabrik FUN_00501610, Typnamen aus der 'TLs'-Liste im Paket).
enum class ObjectType : uint32_t {
    Image = 1,
    String = 2,
    Group = 5,
    ColoredImage = 9,  // "CBV Image": Bild mit vier Eckfarben
};

// Datenblock eines Objekts ('SA' in ObjD, Ziel der Skriptspuren), als Dwords. Aufbau laut 'TLs'-Liste:
//   0..3  Color (4 x int, Reihenfolge B, G, R, A; 255 = voll)
//   4..6  Pivot, 7..9 Position (x rechts, y unten, z Tiefe; Ursprung Bildschirmmitte, 640 x 480)
//   10..13 Rotation (Quaternion x, y, z, w), 14..16 Size
//   17..18 Upper Left, 19..20 Lower Right (UV, nur Bilder)
//   21..36 Eckfarben Top Left, Top Right, Bottom Right, Bottom Left (nur CBV Image)
// Belege: FEObject::GetTopLeft 0x4f6d10 liest Position +0x1c und Size +0x38, Skriptspur "Position" hat
// Offset 7, "Size" Offset 14 (Dump von MU_Main_PC.fng). Farbreihenfolge: siehe docs/frontend/pakete-und-formate.md.
struct ObjectData {
    static constexpr size_t kMaxDwords = 37;
    std::array<uint32_t, kMaxDwords> d{};

    float f(size_t i) const;
    void set_f(size_t i, float v);
    int32_t i(size_t i) const { return static_cast<int32_t>(d[i]); }
};

namespace data_offset {
constexpr size_t Color = 0, Pivot = 4, Position = 7, Rotation = 10, Size = 14, UpperLeft = 17, LowerRight = 19,
                 CornerColors = 21;
}

// Eine Spur eines Skripts: schreibt param_size Bytes ab Dword offset in den Datenblock.
// Schlüssel: der erste ist der Grundwert, alle weiteren sind Abweichungen davon zu einem Zeitpunkt (ms); bei
// Rotationen ist die Abweichung eine Drehung, die mit dem Grundwert multipliziert wird (feng_player.cpp).
// Beleg: FEObject::LoadScripts 0x501ea0 Fall 'Kd' (erster Eintrag in den Grundschlüssel +8, die übrigen
// in die Liste), Werte z. B. QuickRace Init: Alpha 455, Abweichung -455 bei 0 ms, -200 bei 1400 ms.
struct TrackKey {
    int32_t time = 0;
    std::array<uint32_t, 4> value{};
};

struct Track {
    uint8_t param_type = 0;     // 6 = Farbe (int), 5 = Rotation (Quaternion), sonst float
    uint8_t param_size = 0;     // Bytes (4..16)
    uint8_t interpolation = 0;  // 0 = keine, 1 = linear
    uint8_t action = 0;
    uint32_t length = 0;  // ms
    uint32_t offset = 0;  // Dword im Datenblock ('To')
    TrackKey base;
    std::vector<TrackKey> deltas;
};

// Event of a script ('EV', 12 bytes each): at time, message goes to the object target_guid, 0 = to all objects.
struct ScriptEvent {
    uint32_t message = 0;
    uint32_t target_guid = 0;
    uint32_t time = 0;
};

struct Script {
    std::string name;
    uint32_t hash = 0;    // 'Sh' +0
    uint32_t length = 0;  // 'Sh' +4, ms
    uint32_t flags = 0;   // 'Sh' +8, Bit 0 = Schleife (Annahme, siehe docs/frontend/pakete-und-formate.md)
    uint32_t chain = 0;   // 'Sc', Folgeskript
    std::vector<Track> tracks;
    std::vector<ScriptEvent> events;
};

// Antwort eines Objekts auf eine Nachricht ('MsgR': 'Mi' Nachricht, je Antwort 'Ri' Art, 'Ru' Wert, 'Rt' Ziel).
struct Response {
    uint32_t kind = 0;
    uint32_t param = 0;
    uint32_t target = 0;
};

struct MessageHandler {
    uint32_t message = 0;
    std::vector<Response> responses;
};

// Objektflags ('OP' +8). Bit 0: unsichtbar (FEObject::SetInvisible setzt 0x400001, SetVisible löscht Bit 0).
// Bit 28: Knopf, kommt in die Knopfliste des Pakets (FEPackage::LoadObjects 0x5017d0 Fall 'OP').
namespace object_flag {
constexpr uint32_t Invisible = 0x00000001;
constexpr uint32_t Button = 0x10000000;
}  // namespace object_flag

struct FengObject {
    ObjectType type = ObjectType::Image;
    std::string name;
    uint32_t guid = 0;         // 'OP' +0, eindeutige Nummer im Paket (Ziel von Ereignissen, 'PA')
    uint32_t hash = 0;         // 'OP' +4 = feng_hash(name ohne Zähler-Suffix)
    uint32_t flags = 0;        // 'OP' +8
    int32_t resource = -1;     // 'OP' +0xc, Index in die Ressourcenliste, -1 = keine
    uint32_t parent_guid = 0;  // 'PA', 0 = oberste Ebene
    int32_t parent = -1;       // Index des Elternobjekts in FengPackage::objects
    uint32_t data_dwords = 0;  // Länge von 'SA' in Dwords
    ObjectData data;           // Anfangswerte vor dem Init-Skript
    uint32_t image_flags = 0;  // 'If'
    // Nur String: 'St' Text (UTF-16), 'SH' Sprachtext-Hash, 'Sj' Ausrichtung (Bit 0 waagrecht mittig,
    // Bit 1 rechts, Bit 2 senkrecht mittig, Bit 3 unten; FUN_004f48b0, FUN_004f5000/FUN_004f5030),
    // 'Sl' Zeilenabstand, 'Sw' maximale Breite (Umbruch).
    std::u16string text;
    uint32_t label_hash = 0;
    std::string label_name;  // 'SL', name of the language text, e.g. QUICK_RACE for PCHELP_QUICK_RACE
    uint32_t justification = 0;
    int32_t leading = 0;
    uint32_t max_width = 0;
    std::vector<Script> scripts;
    std::vector<MessageHandler> handlers;

    const Script* find_script(uint32_t script_hash) const;
    bool is_button() const { return (flags & object_flag::Button) != 0; }
};

// Ressource eines Pakets ('RsRq' je 24 Byte: Hash des Pfads, Namensoffset in 'RsNm', Art; Lader FUN_005011e0).
struct Resource {
    enum Kind : uint32_t { Texture = 1, Font = 2 };
    std::string path;  // z. B. \Speed\World\Global\Art\FrontendTextures\White16x16.bmp
    uint32_t kind = 0;
    uint32_t path_hash = 0;  // feng_hash(path)
    // feng_hash des Dateinamens ohne Verzeichnis und Endung: Schlüssel der Textur im TPK bzw. der Schrift.
    uint32_t name_hash = 0;
};

struct FengPackage {
    std::string name;         // aus 'PkHd', z. B. MU_Main_PC.fng
    uint32_t chunk_hash = 0;  // Hash vor dem JDLZ-Strom (Chunk 0x30210), 0 bei 0x30203
    uint32_t version = 0;
    uint32_t button_count = 0;  // 'Butn'
    std::vector<Resource> resources;
    std::vector<FengObject> objects;  // Dateireihenfolge, Eltern stehen vor ihren Kindern

    int find_object(uint32_t object_hash) const;  // -1, wenn nicht vorhanden
    int find_guid(uint32_t guid) const;
};

// Liest eine .fng-Datei. Wirft std::runtime_error bei Formatfehlern.
FengPackage parse_feng_package(ByteView fng, uint32_t chunk_hash = 0);

// Alle FEng-Pakete (Chunks 0x30203 und 0x30210) einer Datei, z. B. FrontEnd/FrontB.lzc.
std::vector<FengPackage> load_feng_packages(const ChunkFile& file);

// Sucht ein Paket nach Namen (ohne Rücksicht auf Groß-/Kleinschreibung). nullptr, wenn nicht da.
const FengPackage* find_package(const std::vector<FengPackage>& packages, const std::string& name);

}  // namespace nfsu::frontend
