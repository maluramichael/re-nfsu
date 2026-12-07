// Spielerprofile (game/profiles.h) und Namenseingabe (frontend/text_entry.h) ohne Spieldaten.
#include <string>
#include <vector>

#include "check.h"
#include "core/file.h"
#include "frontend/text_entry.h"
#include "game/career.h"
#include "game/profiles.h"
#include "temp_folder.h"

using namespace nfsu;
using nfsu::test::check;
using nfsu::test::TempFolder;

namespace {

// Karriere ohne Eventdaten: für Stand, Geld und Autos reicht das.
Career empty_career() {
    return Career(std::vector<CareerEvent>{});
}

using Names = std::vector<std::string>;

}  // namespace

NFSU_TEST(profiles_names_and_saves) {
    const TempFolder dir("nfsu_test_profiles");
    Career career = empty_career();
    Profiles profiles(dir.path());
    check(profiles.names().empty() && profiles.current().empty() && !profiles.save(career),
          "ohne Profil: leere Liste, nichts zu speichern");

    check(profiles.create("Max", career) == ProfileCreated::Ok && profiles.current() == "Max", "Profil Max angelegt");
    check(profiles.create("max", career) == ProfileCreated::Exists, "Groß und klein zählt nicht (0x418330)");
    check(profiles.create("", career) == ProfileCreated::Invalid &&
              profiles.create("a b", career) == ProfileCreated::Invalid &&
              profiles.create("..\\x", career) == ProfileCreated::Invalid &&
              profiles.create("ABCDEFGHIJKLM", career) == ProfileCreated::Invalid,
          "nur 1 bis 12 Buchstaben und Ziffern");
    check(valid_profile_name("ABCDEFGHIJKL"), "12 Zeichen gehen");

    career.new_game("MIATA", 1, 100);
    set_part_choice(career.garage().rides["SKYLINE"], 30, 0x1234);
    const float cash = career.cash();
    check(profiles.save(career), "Stand von Max gespeichert");

    check(profiles.create("Eva", career) == ProfileCreated::Ok && !career.active() && career.garage().empty() &&
              career.cash() == 0,
          "neues Profil beginnt leer");
    check(profiles.names() == Names{"Eva", "Max"}, "zuletzt benutzt zuerst");
    check(profiles.select("MAX", career) && profiles.current() == "Max" && career.active() && career.cash() == cash &&
              career.car() == "MIATA" && part_choice(career.garage().rides["SKYLINE"], 30) == 0x1234,
          "Max laden bringt seinen Stand zurück");
    check(!profiles.select("Nobody", career) && career.active(), "unbekannter Name ändert nichts");
    check(profiles.names() == Names{"Max", "Eva"} && Profiles(dir.path()).names() == Names{"Max", "Eva"},
          "Reihenfolge steht auf der Platte");

    // Gerätenamen von Windows sind gültige Profilnamen; der Vorsatz "profile-" hält die Datei davon fern.
    for (const char* device : {"NUL", "CON", "COM1"}) {
        check(profiles.create(device, career) == ProfileCreated::Ok && profiles.save(career) &&
                  file_exists(profiles.save_path(device)),
              std::string("Profil mit dem Namen ") + device);
        check(profiles.remove(device) && !file_exists(profiles.save_path(device)), std::string(device) + " gelöscht");
    }

    check(profiles.select("Eva", career) && profiles.remove("Eva") && profiles.current().empty() &&
              profiles.names() == Names{"Max"} && !profiles.remove("Eva"),
          "das laufende Profil löschen: keins mehr geladen");

    // Kaputter Spielstand: Profil beginnt leer, die Datei bleibt als .bad erhalten.
    dir.write("profile-Max.txt", "kaputt\n");
    check(profiles.select("Max", career) && !career.active() && dir.read("profile-Max.txt.bad") == "kaputt\n",
          "unbrauchbarer Stand wird beiseitegelegt");

    // Höchstzahl 30 (0x4187b0), sie zählt vor dem doppelten Namen.
    for (int i = int(profiles.names().size()); i < int(kProfileLimit); ++i)
        profiles.create("P" + std::to_string(i), career);
    check(profiles.names().size() == kProfileLimit && profiles.create("Max", career) == ProfileCreated::Full &&
              profiles.create("Neu", career) == ProfileCreated::Full,
          "30 Profile, dann ist Schluss");

    // Ordner nicht anlegbar (der Elternordner fehlt): kein Profil.
    Profiles nowhere(dir.file("fehlt\\profile"));
    check(nowhere.create("Max", career) == ProfileCreated::Failed && nowhere.names().empty(),
          "nicht schreibbar wird gemeldet");
}

// Der Spielstand aus der Zeit ohne Profile geht an das erste Profil und bleibt als Datei liegen.
NFSU_TEST(profiles_keep_the_save_from_before) {
    const TempFolder dir("nfsu_test_profiles_old");
    const TempFolder game("nfsu_test_profiles_game");
    Career old = empty_career();
    old.new_game("MIATA", 2, 500);
    game.write("nfsu-career.txt", old.save());

    Career career = empty_career();
    Profiles profiles(dir.path(), game.file("nfsu-career.txt"));
    check(profiles.create("Max", career) == ProfileCreated::Ok && career.active() && career.car() == "MIATA" &&
              career.difficulty() == 2 && career.cash() == old.cash(),
          "erstes Profil übernimmt die vorhandene Karriere");
    check(file_exists(profiles.save_path("Max")) && game.read("nfsu-career.txt") == old.save(),
          "Kopie im Profil, die alte Datei unverändert");
    check(profiles.create("Eva", career) == ProfileCreated::Ok && !career.active(), "zweites Profil beginnt leer");
    check(profiles.remove("Max") && profiles.remove("Eva") && profiles.create("Neu", career) == ProfileCreated::Ok &&
              !career.active() && file_exists(game.file("nfsu-career.txt")),
          "nur das allererste Profil übernimmt, auch nach dem Löschen aller");

    // Liste von Hand gelöscht: ein vorhandener Profilstand wird weder überschrieben noch ersetzt.
    DeleteFileA(dir.file("profiles.txt").c_str());
    Career other = empty_career();
    other.new_game("GOLF", 0, 0);
    dir.write("profile-Zed.txt", other.save());
    Profiles again(dir.path(), game.file("nfsu-career.txt"));
    check(again.create("Zed", career) == ProfileCreated::Ok && career.car() == "GOLF",
          "vorhandener Profilstand gewinnt gegen den alten");
}

NFSU_TEST(profiles_name_entry_rules) {
    using frontend::TextEntry;
    TextEntry e;
    check(!e.active() && e.put('a') == TextEntry::Event::None, "ohne Start nimmt das Feld nichts an");
    e.start(kProfileNameLength);
    for (const char c : std::string("Ma x-1_ä!")) e.put(c);
    check(e.text() == "Max1", "nur Buchstaben und Ziffern: " + e.text());
    check(e.shown() == "Max1|", "Schreibmarke am Ende");
    e.update(200);
    check(e.shown() == "Max1 ", "blinkt nach 0,2 s aus");
    e.update(200);
    check(e.shown() == "Max1|", "und wieder an");
    e.move(-2);
    check(e.shown() == "Ma|1", "mitten im Wort steht die Marke auf dem Zeichen");
    e.put('\b');
    e.put('y');
    check(e.text() == "Myx1", "Rücktaste und Einfügen an der Marke: " + e.text());
    e.move(-10);
    check(e.put('\b') == TextEntry::Event::None, "Rücktaste am Anfang tut nichts");
    e.move(10);
    for (int i = 0; i < 20; ++i) e.put('z');
    check(e.text().size() == kProfileNameLength, "höchstens 12 Zeichen");
    check(e.put('\r') == TextEntry::Event::Accepted && !e.active(), "Eingabe schließt ab");
    e.start(kProfileNameLength);
    check(e.put('\r') == TextEntry::Event::Cancelled, "leerer Abschluss ist ein Abbruch");
    e.start(kProfileNameLength);
    e.put('a');
    check(e.put(27) == TextEntry::Event::Cancelled && e.text().empty(), "Escape bricht ab");
    e.start(kProfileNameLength);
    e.put('a');
    check(e.put('\t') == TextEntry::Event::Accepted && e.text() == "a", "Tab schließt auch ab");
}
