#pragma once
// Szenarien: Textdateien mit einem Schritt je Zeile, damit Abläufe (Strecke laden, Kamera setzen, warten,
// Bild aufnehmen, Zahlen prüfen) automatisch und wiederholbar laufen.
//
//   # Kommentar bis Zeilenende
//   load track 1001
//   load car RX7
//   camera node 10
//   wait 2
//   shot start
//   expect coverage > 20
//
// Befehle bestehen aus einem oder zwei Wörtern ("wait", "load track"); welche es gibt, legt der Ausführende
// fest (ScenarioRunner::add_command). Das ist der Erweiterungspunkt für spätere Module: Rennstart,
// Menüfolgen usw. registrieren eigene Befehle, ohne Parser oder Format zu ändern.
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <vector>

namespace nfsu::validation {

struct ScenarioStep {
    int line = 0;                     // Zeilennummer in der Datei, ab 1
    std::vector<std::string> tokens;  // durch Leerraum getrennte Wörter
    std::string text;                 // Zeile ohne Kommentar, für Meldungen
};

struct Scenario {
    std::string name;  // Dateiname ohne Endung oder erzeugter Name
    std::vector<ScenarioStep> steps;
};

// Fehler beim Prüfen oder Ausführen, Meldung beginnt mit "Zeile N".
class ScenarioError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

Scenario parse_scenario(const std::string& text, const std::string& name);
Scenario load_scenario(const std::string& path);  // Name = Dateiname ohne Endung

// Zahl aus einem Argument, wirft ScenarioError mit Zeilenangabe.
double scenario_number(const ScenarioStep& step, const std::string& arg);

// Befehlstabelle und Ausführung. Handler bekommen den Schritt und nur die Argumente nach dem Befehl.
class ScenarioRunner {
public:
    using Handler = std::function<void(const ScenarioStep& step, const std::vector<std::string>& args)>;

    // name: ein oder zwei Wörter. Argumentzahl min..max (max < 0: beliebig viele).
    void add_command(const std::string& name, int min_args, int max_args, const std::string& usage, Handler handler);

    // Prüft alle Schritte vor dem Lauf (Befehl bekannt, Argumentzahl). Leere Liste = in Ordnung.
    std::vector<std::string> check(const Scenario& s) const;

    // Führt alle Schritte aus. Wirft ScenarioError mit Zeile, wenn ein Schritt scheitert.
    void run(const Scenario& s) const;

    // Hilfe für --help: alle Befehle mit Aufruf.
    std::vector<std::string> usage() const;

private:
    struct Command {
        int min_args = 0;
        int max_args = 0;
        std::string usage;
        Handler handler;
    };
    // Sucht zuerst "wort1 wort2", dann "wort1"; liefert die Zahl der verbrauchten Wörter.
    const Command* resolve(const ScenarioStep& step, size_t& consumed) const;

    std::map<std::string, Command> commands_;
};

// Erzeugte Szenarien für das Massen-Rendering, damit es denselben Weg nimmt wie Szenario-Dateien.
// Auto: ansichten Kamerawinkel rund um das Auto (gleichmäßig verteilt, dazu eine Ansicht von oben).
Scenario car_scenario(const std::string& car, int views);
// Strecke: Gesamtansicht und points Kamerapunkte gleichmäßig entlang der Route.
Scenario track_scenario(const std::string& track_id, int points);

}  // namespace nfsu::validation
