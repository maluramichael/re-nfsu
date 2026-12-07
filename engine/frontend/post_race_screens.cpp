#include "frontend/post_race_screens.h"

#include <algorithm>
#include <numeric>

#include "frontend/feng_text.h"

namespace nfsu::frontend {
namespace {
constexpr int kRows = 4;
constexpr int kButtons = 6;
constexpr uint32_t kPointsEarned = 0x5cf5f8bd;  // "Points Earned:" (0x49ae59)
constexpr uint32_t kTotalPoints = 0x8cc45ab2;   // "Total Points:" (0x49af07)

std::u16string points_text(const LanguageTable& language, uint32_t label, int points) {
    const std::u16string* s = language.find(label);
    return (s ? *s + u" " : std::u16string()) + widen(std::to_string(points));
}
}  // namespace

void fill_post_race_results(PackagePlayer& p, const std::vector<ResultRow>& rows, const LanguageTable& language) {
    for (int row = 1; row <= kRows; ++row) {
        const std::string n = std::to_string(row);
        const bool used = size_t(row) <= rows.size();
        const ResultRow r = used ? rows[size_t(row - 1)] : ResultRow();
        const bool points = used && r.stage_points >= 0;
        for (const char* f : {"Name", "Pos", "CarModel_", "Position_", "RacerColor_", "CarColor_", "Back_", "Corner_"})
            show_named(p, f + n, used);
        for (const char* f : {"Time", "Lead", "BestLap_"}) show_named(p, f + n, used && !points);
        show_named(p, "PointEarned_" + n, points);
        show_named(p, "TotalPoints_" + n, points);
        if (!used) continue;
        set_named_text(p, "Name" + n, r.name);
        set_named_text(p, "CarModel_" + n, r.car);
        set_named_text(p, "Pos" + n, n);
        if (points) {
            set_named_text(p, "PointEarned_" + n, points_text(language, kPointsEarned, r.stage_points));
            set_named_text(p, "TotalPoints_" + n, points_text(language, kTotalPoints, r.total_points));
        } else {
            set_named_text(p, "Time" + n, r.time);
            // Ab Zeile 2 liegt "Time<n>" im Paket außerhalb des Bildes (x = -590) und "Lead<n>" an seiner Stelle:
            // ohne Abstand zum Ersten steht dort der Zeittext ("Knocked Out", "--:--.--", Driftpunkte).
            set_named_text(p, "Lead" + n, row > 1 && r.lead.empty() ? r.time : r.lead);
            set_named_text(p, "BestLap_" + n, r.best);
        }
    }
}

void fill_drag_stats(PackagePlayer& p, const DragStats& s) {
    // Rundentabelle, Online-Block und unbenutzte Zeilen aus (Sichtbarkeit vererbt sich nicht).
    const FengPackage& pkg = p.package();
    const int laps = find_named(p, "AllLapTimesGroup"), online = find_named(p, "ONLINE_REP_GROUP");
    for (size_t i = 0; i < pkg.objects.size(); ++i) {
        const int parent = pkg.objects[i].parent;
        if (int(i) == laps || int(i) == online || (parent >= 0 && (parent == laps || parent == online)) ||
            pkg.objects[i].name.rfind("LapNumber_", 0) == 0)
            p.set_visible(int(i), false);
    }
    for (int row = 6; row <= 9; ++row)
        for (const char* f : {"DataName_", "Data_"}) show_named(p, f + std::to_string(row), false);
    // "FINISH TIME", "TIME BEHIND", "TOP SPEED", "PERFECT SHIFTS", "PERFECT SHIFT %"
    const uint32_t titles[5] = {0xf9d7f4c2, 0xab44ed8b, 0x5d304669, 0x680ac597, 0x050b14e9};
    for (int i = 0; i < 5; ++i)
        if (const int o = find_named(p, "DataName_" + std::to_string(i + 1)); o >= 0) p.set_label(o, titles[i]);
    if (s.retired_label == 0)
        set_named_text(p, "Data_1", s.time);
    else if (const int o = find_named(p, "Data_1"); o >= 0)
        p.set_label(o, s.retired_label);
    set_named_text(p, "Data_2", s.behind);
    set_named_text(p, "Data_3", std::to_string(s.top_speed_kmh) + " KM/H");
    set_named_text(p, "Data_4", std::to_string(s.perfect) + "/" + std::to_string(s.shifts));
    set_named_text(p, "Data_5", std::to_string(s.shifts ? s.perfect * 100 / s.shifts : 0) + " %");
    set_named_text(p, "RacerName", s.name);
    set_named_text(p, "RaceFinishedPosition", s.place > 0 ? std::to_string(s.place) : "-");
}

std::vector<ResultRow> tournament_rows(const CareerRun& run, bool standings) {
    std::vector<size_t> order = run.standings();
    if (!standings) {
        order.resize(run.entrants().size());
        std::iota(order.begin(), order.end(), size_t(0));
        auto place = [&](size_t k) {
            const StageRow* r = run.row(run.stage_index(), run.entrants()[k].id);
            return r ? r->place : 100;
        };
        std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return place(a) < place(b); });
    }
    std::vector<ResultRow> rows;
    for (size_t k : order) {
        const CareerEntrant& e = run.entrants()[k];
        ResultRow r;
        r.name = e.name;
        r.car = e.car;
        r.stage_points = run.stage_points(e.id);
        r.total_points = run.total_points(e.id);
        rows.push_back(std::move(r));
    }
    return rows;
}

void fill_post_race_menu(PackagePlayer& p, const std::vector<PostRaceButton>& buttons) {
    int focus = -1;
    for (int i = 1; i <= kButtons; ++i) {
        const std::string n = std::to_string(i);
        const bool used = size_t(i) <= buttons.size();
        const int o = find_named(p, "Button" + n);
        show_named(p, "Button" + n, used);
        show_named(p, "Button_" + n, used);
        if (o < 0) continue;
        p.set_enabled(o, used);
        if (!used) continue;
        const PostRaceButton& b = buttons[size_t(i - 1)];
        p.set_label(o, b.label);
        const int caption = find_named(p, "Button_" + n);
        if (caption >= 0) p.set_label(caption, b.label);
        if (b.action == PostRaceAction::Statistics)
            p.set_enabled(o, false);
        else if (focus < 0 || b.action == PostRaceAction::NextRace)
            focus = o;
    }
    p.set_focus(focus);
}

int post_race_focused(const PackagePlayer& p) {
    for (int i = 1; i <= kButtons; ++i)
        if (p.focus() >= 0 && p.focus() == find_named(p, "Button" + std::to_string(i))) return i - 1;
    return -1;
}

}  // namespace nfsu::frontend
