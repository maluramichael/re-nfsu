#pragma once
#include <cstdint>
#include <string_view>

namespace nfsu::frontend {

// FEng::HashName (Speed.exe 0x4fd230): wie bStringHash (h = h * 33 + c, Start 0xFFFFFFFF), aber
// Kleinbuchstaben a..z werden vorher zu Großbuchstaben. Inline auch in FEngFont_Init 0x4f44c0 zu sehen.
// Damit sind Objektnamen ("QuickRace" -> 0xde511657, Caliko06 frontend_menu.md), Ressourcenpfade und
// Schriftnamen adressiert. Texturen in den Paketen (TPK) nutzen denselben Wert, weil ihre Namen dort
// schon groß geschrieben stehen ("WHITE16X16" -> 0xe2a5c626).
constexpr uint32_t feng_hash(std::string_view s) {
    uint32_t h = 0xFFFFFFFFu;
    for (char c : s) {
        uint8_t b = static_cast<uint8_t>(c);
        if (b >= 'a' && b <= 'z') b = static_cast<uint8_t>(b - 0x20);
        h = static_cast<uint32_t>(uint64_t{h} * 33u + b);  // in 32 bit MSVC 14.1 warns C4307 at compile time
    }
    return h;
}

// Nachrichten-Hashes des FEng (Caliko06 gameflow.md Abschnitt 4, frontend_menu.md).
namespace message {
constexpr uint32_t Accept = 0x0c407210;       // Taste "Auswahl" auf dem aktiven Knopf
constexpr uint32_t Back = 0x911ab364;         // Taste "Zurück"
constexpr uint32_t Highlight = 0xabc08912;    // Knopf bekommt den Fokus (cFEng::SetCurrentButton 0x4f5ed0)
constexpr uint32_t Unhighlight = 0x55d1e635;  // Knopf verliert den Fokus (ebenda)
// Arrow keys on a row of the options: the row lights its arrow (0x4d6af0, 0x4bff40).
constexpr uint32_t kLeft = 0x9120409e, kRight = 0xb5971bf1;
}  // namespace message

// Skript-Hashes (FEng::HashName der Skriptnamen, im Paket als 'Sh' gespeichert).
namespace script {
constexpr uint32_t Init = 0x001744b3;       // "Init", läuft beim Laden (FEPackage::LoadObjects 0x5013a0 sucht 0x1744b3)
constexpr uint32_t Highlight = 0x249db7b7;  // feng_hash("HighLight"), 'Sh' in MU_Main_PC.fng
constexpr uint32_t Unhighlight = 0x7ab5521a;                                  // feng_hash("UnHighLight")
constexpr uint32_t kHide = feng_hash("HIDE"), kAppear = feng_hash("APPEAR");  // parts that fade in one after another
}  // namespace script

constexpr uint32_t kOkLabel = 0x639;  // "OK", button of the windows

// Language texts that several pages ask with.
namespace question_text {
constexpr uint32_t kInstallPart = 0x76d94941;  // "Install this part now?"
}  // namespace question_text

// Language texts with which several shops refuse a part.
namespace refusal_text {
constexpr uint32_t kInstalled = 0x368294c0;     // "That part is already installed."
constexpr uint32_t kTooExpensive = 0x2c0344a3;  // "Your bankroll is too low to buy this part"
constexpr uint32_t kNeedsLevel1 = 0xe82e5ffb;   // "You must install level 1 upgrade before ..."
constexpr uint32_t kNeedsLevel2 = 0xe82e5ffc;   // the same for level 2 before level 3
}  // namespace refusal_text

}  // namespace nfsu::frontend
