#pragma once

namespace nfsu::frontend {

// Menütasten. Customize: "Customize Car" in der Autowahl (im Spiel JOY_EVENT_FENG_BUTTON1), in der Tastenbelegung
// "Vorgaben wiederherstellen". Delete und Quit sind die Tasten D und Q der Leiste PC_menubar auf dem Profilbildschirm
// (0x4e71e3, 0x4e7067). Tutorial is T, the explainer of drag and drift in the quick race mode list.
enum class MenuKey { Up, Down, Left, Right, Accept, Back, Customize, Delete, Quit, Tutorial };

}  // namespace nfsu::frontend
