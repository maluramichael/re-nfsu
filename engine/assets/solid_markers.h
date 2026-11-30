#pragma once
#include <cstdint>
#include <unordered_map>
#include <vector>

#include "assets/chunk.h"
#include "core/math.h"

namespace nfsu {

// Marker eines Solids (Chunk 0x13401a, 0x50 Byte je Eintrag): +0 Namenshash (z. B. LEFT_HEADLIGHT, RIGHT_EXHAUST,
// REAR_LICENSE_PLATE, MARKER_BRAKE), +0x10 4x4-Matrix in Zeilen (Translation in Zeile 3 = +0x40).
// Quelle: Caliko06 docs/re/assets.md Zeile 0x13401a; Speed.exe FUN_0056cc40 (Lichter: Hash +0, Position +0x40..+0x48,
// Richtung +0x30..+0x38) und CarRenderInfo 0x56a130 (Auspuff- und Kennzeichenlisten aus denselben Records).
// Lokale z-Achse zeigt bei Scheinwerfern nach vorn (+x des Autos), bei Rücklichtern und Auspuff nach hinten (Daten RX7).
struct SolidMarker {
    uint32_t hash = 0;
    Mat4 matrix;
    Vec3 position() const { return {matrix.m[3][0], matrix.m[3][1], matrix.m[3][2]}; }
};

// Markernamen, die CarRenderInfo 0x56a130 auswertet (Hashes aus dem Dekompilat, Namen per bStringHash aufgelöst;
// als Zahlen, weil v141 string_hash im constexpr-Kontext als Überlauf warnt, test_car_model prüft die Namen).
namespace marker_hash {
constexpr uint32_t LeftHeadlight = 0x9db90133;      // "LEFT_HEADLIGHT", Lichtschein (FUN_0056cc40)
constexpr uint32_t RightHeadlight = 0xd09091c6;     // "RIGHT_HEADLIGHT"
constexpr uint32_t LeftBrakelight = 0x31a66786;     // "LEFT_BRAKELIGHT"
constexpr uint32_t RightBrakelight = 0xbf700a79;    // "RIGHT_BRAKELIGHT"
constexpr uint32_t Exhaust = 0xa5b28001;            // "EXHAUST"; alle Auspuffmarker -> Liste obj+0x67c (Slot 15)
constexpr uint32_t LeftExhaust = 0xbcf8a18b;        // "LEFT_EXHAUST"
constexpr uint32_t RightExhaust = 0xbd7cf15e;       // "RIGHT_EXHAUST"
constexpr uint32_t CentreExhaust = 0xdf066a41;      // "CENTRE_EXHAUST"
constexpr uint32_t ExhaustLeft = 0xa2799c2b;        // "EXHAUST_LEFT"
constexpr uint32_t ExhaustRight = 0xf21be91e;       // "EXHAUST_RIGHT"
constexpr uint32_t RearLicensePlate = 0xc805f7e0;   // "REAR_LICENSE_PLATE"; Kennzeichen -> Liste obj+0x704 (Slot 18)
constexpr uint32_t LicensePlateRear = 0x494ed280;   // "LICENSE_PLATE_REAR"
constexpr uint32_t Brake = 0xea8dfb05;              // "MARKER_BRAKE" im Rad-Solid; y-Wert nach obj+0x540
}  // namespace marker_hash

// Marker aller Solids einer Datei, Schlüssel = Solid-Namenshash.
// Die Anzahl ergibt sich aus der Chunkgröße / 0x50; davor können bis zu 8 Byte Ausrichtungsfüllung liegen.
std::unordered_map<uint32_t, std::vector<SolidMarker>> load_solid_markers(const ChunkFile& file);

}  // namespace nfsu
