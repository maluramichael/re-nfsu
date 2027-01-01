#pragma once
// Nach dem Ziel ohne Grafik: die Zeilen des Ergebnisses aus dem Rennen und der Ablauf der Seiten. Ergebnis
// (PostRaceResults.fng), im Drag danach die Schaltstatistik (PostRaceStats.fng, links und rechts blättern durch die
// Fahrer), im Turnier die Gesamtwertung, die Style-Punkte (StyleAnimator.fng, RewardPopup.fng), in der Karriere das
// PostRaceMenu.fng. Die Pakete füllt post_race_screens, die Karriereregeln stehen in game/career_run.
#include <functional>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "core/race_time.h"
#include "frontend/menu_bar.h"
#include "frontend/menu_mouse.h"
#include "frontend/post_race_screens.h"
#include "game/race_simulation.h"

namespace nfsu::frontend {

// Split screen: "Player 1" or "Player 2" in the language of the game, player counts from 0.
std::string split_player_name(const LanguageTable& language, size_t player);

// "m:ss.hh" for the log. The pages write their times with format_race_time (core/race_time.h).
std::string format_result_time(double seconds);

// What the pages need of the player's language and profile.
struct ResultTexts {
    const LanguageTable& language;  // belongs to the caller
    TimeStyle time_style = TimeStyle::Points;
    std::string player = "Player";  // name of the driver, from the loaded profile
};

// Ergebnis ohne Punktwertung: je Platz Name, Auto, Zeit, Abstand zum Ersten und beste Runde; beim Driften die Punkte
// der Rangliste statt der Zeit. run: laufendes Karriere-Event (Namen und Autos der Gegner) oder nullptr.
std::vector<ResultRow> race_result_rows(const RaceSimulation& sim, const CareerRun* run, const ResultTexts& texts);

// Schaltstatistik eines Fahrers im Dragrennen (Reihenfolge des Rennens, 0 = Spieler).
DragStats race_drag_stats(const RaceSimulation& sim, const CareerRun* run, size_t racer, const ResultTexts& texts);

// Abrechnung der Style-Punkte für die Seiten: before sind die Punkte im Profil, rewards die Tabelle aus GLOBALB.
// reputation: Sternwertung des Autos als Faktor (game/style_points.h).
StyleResult style_result(const StylePoints& style, int before, const std::vector<StyleReward>& rewards,
                         float reputation = 1.0f);

struct ResultsKeys {
    bool up = false, down = false, left = false, right = false, accept = false, back = false;
};

// Wohin es nach den Seiten geht.
enum class ResultsExit {
    Menu,        // Schnellrennen: Hauptmenü
    LeaveEvent,  // Karriere-Event abschließen oder aufgeben
    RunStage,    // die laufende Etappe fahren (run ist dafür schon vorgerückt oder zurückgesetzt)
    Quit,        // QUIT of the bar, answered with OK: end of the program
};

class ResultsFlow {
public:
    enum class Page { Results, DragStats, Reputation, Standings, Style, Reward, Menu };
    // Zeigt ein Paket aus INGAMEB.BUN (hud::Hud::show_screen).
    using ShowScreen = std::function<PackagePlayer*(const std::string& package)>;

    // sim, texts.language und run gehören dem Aufrufer; die Etappe muss in run schon eingetragen sein. Zeigt die erste
    // Seite.
    ResultsFlow(ShowScreen show, const RaceSimulation& sim, CareerRun* run, ResultTexts texts);

    // Prüfläufe: nach so vielen Sekunden je Seite allein weiter, 0 = nur mit Taste.
    void set_auto_advance(float seconds) { auto_advance_ = seconds; }
    // Style-Punkte des Rennens: nach den Ergebnisseiten kommt StyleAnimator.fng (nur mit Summe ungleich 0, 0x49e0b0),
    // danach je neuer Belohnung RewardPopup.fng. Vor dem ersten update setzen.
    void set_style(StyleResult style) { style_ = std::move(style); }
    // Race between games: change of the online reputation, on a page after the places. Call it again with refresh().
    void set_reputation(int change) { reputation_ = change; }
    // Etappe oder Event neu begonnen: die Punkte dieses Rennens werden nicht verbucht (0x4973d0).
    bool restarted() const { return restarted_; }
    std::optional<ResultsExit> update(const ResultsKeys& keys, float dt);
    // The window shall close, as FrontEndFlow::request_window_close.
    [[nodiscard]] bool request_quit();
    // Race between games: somebody else has finished, the page shows it.
    void refresh();
    // Bar and "QUIT TO WINDOWS ?" of the pages; without them the pages have neither.
    void set_bar(const FengPackage* bar, const FengPackage* question) {
        bar_package_ = bar;
        question_package_ = question;
        make_bar();
    }
    const PackagePlayer* bar() const { return bar_ ? &bar_->player() : nullptr; }
    const PackagePlayer* question() const { return question_.get(); }
    // Mouse: selects the button under the pointer; returns the keys that do the same as a click.
    ResultsKeys point(const MenuPointer& pointer, const std::vector<Font>* fonts);

    Page page() const { return page_; }
    size_t stats_racer() const { return stats_racer_; }  // Fahrer auf der Statistikseite
    // Knöpfe des PostRaceMenu (Seite Menu) und der markierte, -1 ohne.
    const std::vector<PostRaceButton>& buttons() const { return buttons_; }
    int focused() const;

private:
    void open_screen(const std::string& package);
    void make_bar();
    std::optional<ResultsExit> answer(const ResultsKeys& keys);
    std::optional<ResultsExit> update_style_page(const ResultsKeys& keys, float dt, bool pilot);
    std::optional<ResultsExit> update_result_page(const ResultsKeys& keys, bool pilot);
    void show_results();
    void fill_results();
    void show_drag_stats(size_t racer);
    void show_reputation();
    void show_standings();
    void show_menu();
    void show_style();
    void show_reward(size_t index);
    std::optional<ResultsExit> leave();  // nach der letzten Ergebnisseite: PostRaceMenu oder Hauptmenü
    std::optional<ResultsExit> choose(PostRaceAction action);

    ShowScreen show_;
    const RaceSimulation& sim_;
    CareerRun* run_ = nullptr;  // nullptr: Schnellrennen
    ResultTexts texts_;
    PackagePlayer* screen_ = nullptr;
    const FengPackage* bar_package_ = nullptr;
    const FengPackage* question_package_ = nullptr;
    std::unique_ptr<MenuBar> bar_;
    std::unique_ptr<PackagePlayer> question_;
    Page page_ = Page::Results;
    size_t stats_racer_ = 0;
    std::vector<PostRaceButton> buttons_;
    float shown_for_ = 0;
    float auto_advance_ = 0;
    StyleResult style_;
    size_t style_shown_ = 0;  // laufender Posten, rows.size() = Endansicht
    float style_clock_ = 0;
    size_t reward_ = 0;
    std::optional<int> reputation_;
    bool restarted_ = false;
};

}  // namespace nfsu::frontend
