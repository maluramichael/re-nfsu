#include "autopilot/autopilot.h"

#include <algorithm>
#include <cstdio>

#include "autopilot/car_setup.h"
#include "core/log.h"
#include "frontend/feng_text.h"
#include "game/career_race.h"

namespace nfsu::autopilot {

using frontend::MenuKey;

namespace {

constexpr float kKeyPause = 0.3f;      // s zwischen zwei Menütasten (die Bildschirme blenden ein)
constexpr float kMenuHang = 90.0f;     // s Spielzeit ohne jede Änderung in einem Menü
constexpr float kEventHang = 3600.0f;  // s Spielzeit ohne Ergebnis eines Events
constexpr float kRaceStall = 120.0f;   // s ohne Fortschritt im Rennen: neu starten
constexpr float kRaceLimit = 900.0f;   // s Rennzeit
constexpr float kPauseHang = 30.0f;
constexpr int kMaxAttempts = 8;  // je Rennen, dann gilt es als nicht lösbar
constexpr int kTriesPerCar = 2;  // lost races before he drives with fewer parts

const char* mode_name(const CareerEvent& e) {
    static const char* const kModes[] = {"Rundkurs", "Drag", "Sprint", "Drift", "Zeitfahrt", "Knockout"};
    return e.kind == 8 ? "Safety Race" : e.kind == 1 ? "Turnier" : e.mode < 6 ? kModes[e.mode] : "?";
}

}  // namespace

Autopilot::Autopilot(Settings settings) : settings_(std::move(settings)) {
    menu_.set(settings_.driver, settings_.difficulty);
}

void Autopilot::mode_changed() {
    if (driver_) tally_.respots += driver_->respots();
    driver_.reset();
    pad_ = {};
    restarting_ = false;
    answered_ = false;
    stalled_race_ = 0;
    best_progress_ = -1;
    unchanged_for_ = 0;
    signature_.clear();
    wait_ = (std::max)(wait_, 0.5f);
}

uint32_t Autopilot::take_event_start() {
    const uint32_t e = event_start_;
    event_start_ = 0;
    return e;
}

std::string Autopilot::overlay() const {
    char buf[96];
    if (done_ && !failed())
        std::snprintf(buf, sizeof(buf), "fertig, Hilfen: %d", settings_.help_count);
    else if (failed())
        std::snprintf(buf, sizeof(buf), "abgebrochen bei Rennen %d/%d, Hilfen: %d", next_number_, total_events_,
                      settings_.help_count);
    else
        std::snprintf(buf, sizeof(buf), "Rennen %d/%d, Hilfen: %d", (std::min)(next_number_, total_events_),
                      total_events_, settings_.help_count);
    return buf;
}

std::string Autopilot::summary() const {
    char buf[640];
    std::snprintf(
        buf, sizeof(buf),
        "Autopilot: Ergebnis: %d Events gefahren, %d gewonnen, %d verloren, %d wiederholt, %d Etappen, %d mal "
        "zurückgesetzt, %d mal gespeichert und neu geladen, Finale %s, Abspann %s, Hilfen: %d (%s)%s%s",
        tally_.events, tally_.won, tally_.lost, tally_.repeated, tally_.stages,
        tally_.respots + (driver_ ? driver_->respots() : 0), tally_.reloads, tally_.finale ? "ja" : "nein",
        tally_.credits ? "ja" : "nein", settings_.help_count,
        settings_.helps.empty() ? "keine" : settings_.helps.c_str(), failed() ? ", Abbruch: " : "", failure_.c_str());
    return buf;
}

// Abbruch mit allem, was zum Nachstellen nötig ist.
void Autopilot::fail(const Scene& scene, const std::string& why) {
    failure_ = why;
    done_ = true;
    log_line("Autopilot: HÄNGT: %s (Event %u, Versuch %d)", why.c_str(), event_, attempt_ + 1);
    if (scene.menu) {
        const frontend::PackagePlayer& page = scene.menu->player();
        const int focus = page.focus();
        log_line("Autopilot: Bildschirm %s, Fokus %s, Fenster %s, Karte Event %u",
                 frontend::screen_name(scene.menu->screen()),
                 focus >= 0 ? page.package().objects[size_t(focus)].name.c_str() : "-",
                 scene.menu->dialog() ? "offen" : "zu", scene.menu->map_event());
    }
    if (scene.career) {
        std::string open;
        for (const uint32_t id : scene.career->open_events()) open += " " + std::to_string(id);
        log_line("Autopilot: Bargeld %.0f, offene Events%s", scene.career->cash(), open.c_str());
    }
    if (scene.race) {
        const RacerStatus& me = scene.race->race().racer(0);
        const Vehicle& car = *scene.race->racer(0).vehicle;
        log_line(
            "Autopilot: Strecke %d, Rennzeit %.1f s, Platz %d, Fortschritt %.2f, Auto %s bei (%.0f, %.0f, %.1f) "
            "%.0f km/h Gang %d",
            scene.race->track_info().id, scene.race->race().race_time(), me.position, me.progress,
            scene.race->racer(0).car.c_str(), car.position().x, car.position().y, car.position().z, car.speed() * 3.6f,
            car.gear());
    }
}

void Autopilot::watch(const Scene& scene, float dt) {
    since_result_ += dt;
    if (since_result_ > kEventHang) return fail(scene, "kein Event-Ergebnis seit einer Stunde Spielzeit");
    std::string now;
    float limit = kMenuHang;
    if (scene.movie) {
        now = "film";
        limit = 300.0f;
    } else if (scene.menu) {
        const frontend::FrontEndFlow& m = *scene.menu;
        now = std::string(frontend::screen_name(m.screen())) + " " + std::to_string(m.player().focus()) + " " +
              std::to_string(m.map_event()) + (m.dialog() ? " d" : "");
        if (scene.career) now += " " + std::to_string(int(scene.career->cash()));
        if (m.screen() == frontend::Screen::Credits) now += " " + std::to_string(int(m.credits().seconds_left() / 10));
    } else if (scene.pause) {
        now = "pause";
        limit = kPauseHang;
    } else if (scene.results) {
        now = "ergebnis " + std::to_string(int(scene.results->page())) + " " + std::to_string(scene.results->focused());
    } else {
        unchanged_for_ = 0;  // das Rennen überwacht race()
        return;
    }
    unchanged_for_ = now == signature_ ? unchanged_for_ + dt : 0.0f;
    signature_ = now;
    if (unchanged_for_ > limit) fail(scene, "keine Änderung auf " + now);
}

void Autopilot::finish_event(const Career& career) {
    const CareerEvent* e = career.event(event_);
    const bool won = career.status(event_) == EventStatus::Won;
    since_result_ = 0;
    if (won) {
        ++tally_.won;
        if (e && e->kind != 8) ++next_number_;
    }
    log_line("Autopilot: Event %u (%s, %u Etappe(n)) %s nach %d Versuch(en), Bargeld %.0f, %d von %d", event_,
             e ? mode_name(*e) : "?", e ? unsigned(e->stages.size()) : 0u, won ? "gewonnen" : "verloren", retries_ + 1,
             career.cash(), next_number_ - 1, total_events_);
    if (won) menu_.request_reload();
    event_ = 0;
}

Input Autopilot::update(const Scene& scene, float dt) {
    pad_ = {};
    if (done_) return {};
    watch(scene, dt);
    if (done_) return {};
    wait_ -= dt / settings_.pace;
    if (scene.menu) menu_seen_ = true;
    if (scene.movie) {
        if (settings_.watch_films && menu_seen_) return {};
        // Wie ein Spieler: Eingabetaste überspringt den Film.
        if (wait_ > 0) return {};
        wait_ = 1.0f;
        return {MenuKey::Accept};
    }
    if (scene.race) return race(scene, dt);
    if (!scene.menu || !scene.career) return {};
    if (scene.career->active() && total_events_ == 112) {
        int total = 0, won = 0;
        for (const CareerEvent& e : scene.career->events())
            if (e.id != 0 && e.kind != 8) ++total, won += scene.career->status(e.id) == EventStatus::Won;
        total_events_ = total;
        if (tally_.events == 0) next_number_ = won + 1;
    }
    if (event_ && !scene.run && !to_garage_) finish_event(*scene.career);
    if (wait_ > 0) return {};
    wait_ = kKeyPause;
    const MenuStep step = menu_.step(*scene.menu, *scene.career);
    if (const std::optional<bool> same = menu_.take_reload_result()) {
        ++tally_.reloads;
        log_line("Autopilot: Profil neu geladen, Stand %s", *same ? "gleich" : "ANDERS");
        if (!*same) {
            fail(scene, "der neu geladene Spielstand ist anders");
            return {};
        }
        if (settings_.play_to && scene.career->status(settings_.play_to) == EventStatus::Won) {
            log_line("Autopilot: Teilstrecke bis Event %u gefahren", settings_.play_to);
            done_ = true;
            return {};
        }
    }
    if (menu_.finale_seen()) tally_.finale = true;
    if (menu_.credits_seen()) {
        tally_.credits = true;
        done_ = true;
    }
    if (!menu_.problem().empty()) {
        fail(scene, menu_.problem());
        return {};
    }
    Input in;
    in.key = step.key;
    in.typed = step.typed;
    return in;
}

Input Autopilot::pause(const Scene& scene) {
    if (wait_ > 0) return {};
    wait_ = kKeyPause;
    if (!restarting_) return {std::nullopt, true};  // Escape: weiter
    if (const frontend::PackagePlayer* question = scene.pause->dialog()) {
        if (!frontend::answer_is_ok(*question)) return {MenuKey::Left};
        ++attempt_;
        ++retries_;
        ++tally_.repeated;
        restarting_ = false;
        return {MenuKey::Accept};
    }
    const frontend::PackagePlayer& page = scene.pause->player();
    const int focus = page.focus();
    const bool on_restart = focus >= 0 && page.package().objects[size_t(focus)].name == "OptionName_2";
    return {on_restart ? MenuKey::Accept : MenuKey::Down};
}

// A lost race is driven again, also one of a tournament: the button is there after every stage.
PostRaceAction Autopilot::after_race(const Scene& scene) const {
    const CareerRun& run = *scene.run;
    const bool may_retry = attempt_ + 1 < kMaxAttempts;
    if (weaker_car(scene))
        return run.is_tournament() && run.has_next_stage() ? PostRaceAction::QuitTournament : PostRaceAction::Continue;
    if (!run.is_tournament())
        return !run.player_won() && may_retry ? PostRaceAction::Restart : PostRaceAction::Continue;
    const bool last = run.stage_index() + 1 >= run.stage_count();
    const bool enough = last ? run.player_won() : career_stage_won(run, run.rows(run.stage_index()));
    if (!enough && may_retry) return PostRaceAction::RestartRace;
    // Ohne Zieleinlauf gibt es kein "Next Race".
    return run.has_next_stage() ? PostRaceAction::NextRace : PostRaceAction::Continue;
}

std::optional<UpgradeSpec> Autopilot::weaker_car(const Scene& scene) const {
    const CareerRun& run = *scene.run;
    const bool last = run.stage_index() + 1 >= run.stage_count();
    const bool lost = last ? !run.player_won() : !career_stage_won(run, run.rows(run.stage_index()));
    const bool road = !scene.race->drag() && !scene.race->drift() && scene.race->racer_count() > 1;
    if (!lost || !road || attempt_ + 1 < kTriesPerCar) return std::nullopt;
    return one_class_lower(scene.race->stock_car(0), scene.race->racer(0).upgrades);
}

Input Autopilot::results(const Scene& scene) {
    if (wait_ > 0 || answered_) return {};
    wait_ = 0.5f;
    const frontend::ResultsFlow& flow = *scene.results;
    if (flow.page() != frontend::ResultsFlow::Page::Menu || !scene.run) return {MenuKey::Accept};
    const CareerRun& run = *scene.run;
    const PostRaceAction wanted = after_race(scene);
    int index = -1;
    for (size_t i = 0; i < flow.buttons().size(); ++i)
        if (flow.buttons()[i].action == wanted) index = int(i);
    if (index < 0) return {MenuKey::Accept};
    const int focus = flow.focused();
    if (focus != index) return {focus < index ? MenuKey::Up : MenuKey::Down};  // the first button is at the bottom
    const std::optional<UpgradeSpec> weaker = weaker_car(scene);               // before attempt_ counts on
    if (wanted == PostRaceAction::Restart || wanted == PostRaceAction::RestartRace) {
        ++attempt_;
        ++retries_;
        ++tally_.repeated;
        log_line("Autopilot: Event %u verloren, Versuch %d", event_, attempt_ + 1);
    }
    if (wanted == PostRaceAction::NextRace) attempt_ = 0;
    answered_ = true;
    if (weaker) {
        menu_.fit_for(event_, weaker->level);
        to_garage_ = true;
        attempt_ = 0;
        ++retries_;
        ++tally_.repeated;
        log_line("Autopilot: Event %u verloren, next try one performance class lower", event_);
        return {MenuKey::Accept};
    }
    if (wanted == PostRaceAction::Continue && !run.player_won())
        fail(scene, "Event nach " + std::to_string(kMaxAttempts) + " Versuchen nicht gewonnen");
    return {MenuKey::Accept};
}

Input Autopilot::race(const Scene& scene, float dt) {
    if (scene.results) {
        if (!stage_counted_) {
            stage_counted_ = true;
            ++tally_.stages;
            const RacerStatus& me = scene.race->race().racer(0);
            if (const CareerRun* run = scene.run; run && run->stage_recorded()) {
                const bool won = career_stage_won(*run, run->rows(run->stage_index()));
                if (!won) ++tally_.lost;
                log_line("Autopilot: Event %u Etappe %d: %s, Platz %d, %.1f s%s", event_, run->stage_index() + 1,
                         won ? "vorn" : "nicht vorn", run->row(run->stage_index(), 0)->place, me.finish_time,
                         me.finished ? "" : " (nicht im Ziel)");
                if (scene.race->drift())
                    log_line("Autopilot: Driftpunkte %.0f, Platz %d", scene.race->drift()->total(),
                             scene.race->drift()->player_place());
            }
        }
        return results(scene);
    }
    if (scene.pause) return pause(scene);
    const uint32_t id = scene.run ? scene.run->event().id : 0;
    to_garage_ = false;
    if (id && id != event_) {
        event_ = id;
        event_start_ = id;
        attempt_ = 0;
        retries_ = 0;
        ++tally_.events;
    }
    if (!driver_) {
        driver_ = std::make_unique<RacePilot>(*scene.race, attempt_);
        stage_counted_ = false;
    }
    pad_ = driver_->drive(dt);

    const Race& race = scene.race->race();
    if (race.state() != RaceState::Running || race.racer(0).finished) return {};
    const float progress = race.racer(0).progress;
    if (progress > best_progress_ + 0.01f) {
        best_progress_ = progress;
        stalled_race_ = 0;
    } else {
        stalled_race_ += dt;
    }
    since_result_ = (std::min)(since_result_, kEventHang - kRaceLimit);  // ein laufendes Rennen ist kein Hänger
    if (!restarting_ && (stalled_race_ > kRaceStall || race.race_time() > kRaceLimit)) {
        if (attempt_ + 1 >= kMaxAttempts) {
            fail(scene, "Rennen ohne Fortschritt");
            return {};
        }
        log_line("Autopilot: Event %u, kein Fortschritt (%.0f s, %.2f), Neustart über die Pause", event_,
                 race.race_time(), progress);
        restarting_ = true;
        pad_ = {};
        return {std::nullopt, true};
    }
    return {};
}

}  // namespace nfsu::autopilot
