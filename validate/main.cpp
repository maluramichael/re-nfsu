// nfsu_validate.exe: lädt jede Chunk-Datei der Installation, rendert jedes Auto und jede Strecke offscreen,
// führt Szenario-Dateien aus und schreibt einen Bericht (report.html, report.json).
//
//   nfsu_validate [-data <spielverzeichnis>] [--out <ordner>] [--shard i/n] [--only files,cars,tracks,scenarios]
//                 [--filter <text>] [--size 640x480] [--views 4] [--points 4] [--scenarios <ordner>]
//                 [--scenario <datei>] [--list] [--help]
//   nfsu_validate --merge [--out <ordner>]     führt alle <ordner>/results-*.tsv zu einem Bericht zusammen
//
// Parallel: tools/validate.ps1 startet n Instanzen mit --shard 0/n .. n-1/n und ruft danach --merge auf.
#include <windows.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <exception>
#include <memory>
#include <string>
#include <vector>

#include "core/file.h"
#include "core/log.h"
#include "offscreen.h"
#include "re/mem_limit.h"
#include "stage.h"
#include "validation/file_check.h"
#include "validation/inventory.h"
#include "validation/png.h"
#include "validation/records.h"
#include "validation/report.h"
#include "validation/scenario.h"

using namespace nfsu;
using namespace nfsu::validation;
using nfsu::validate::Offscreen;
using nfsu::validate::Stage;

namespace {

constexpr uint32_t kClearRgb = 0x1e222c;  // muss zu Stage (stage.cpp kClear) passen
constexpr float kSimStep = 1.0f / 60.0f;  // fester Simulationsschritt für "wait"

struct Options {
    std::string data_dir;
    std::string out_dir;
    std::string scenario_dir;
    std::string scenario_file;
    std::string only = "files,cars,tracks,scenarios";
    std::string filter;
    Shard shard;
    bool sharded = false;
    bool merge = false;
    bool list = false;
    bool help = false;
    int width = 640, height = 480;
    int views = 4, points = 4;
};

std::string parent_dir(const std::string& p) {
    const size_t cut = p.find_last_of("\\/");
    return cut == std::string::npos ? std::string(".") : p.substr(0, cut);
}

bool dir_exists(const std::string& p) {
    const DWORD a = GetFileAttributesA(p.c_str());
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}

void create_directories(const std::string& path) {
    for (size_t i = 0; i <= path.size(); ++i) {
        if (i == path.size() || path[i] == '\\' || path[i] == '/') {
            const std::string prefix = path.substr(0, i);
            if (!prefix.empty() && prefix.back() != ':' && !dir_exists(prefix))
                CreateDirectoryA(prefix.c_str(), nullptr);
        }
    }
    if (!dir_exists(path)) throw std::runtime_error("Ordner nicht anlegbar: " + path);
}

std::vector<std::string> list_files(const std::string& dir, const std::string& pattern) {
    std::vector<std::string> out;
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(path_join(dir, pattern).c_str(), &fd);
    if (h == INVALID_HANDLE_VALUE) return out;
    do {
        if (!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) out.push_back(path_join(dir, fd.cFileName));
    } while (FindNextFileA(h, &fd));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}

Options parse_options(int argc, char** argv) {
    Options o;
    const std::string exe = exe_directory();
    // Neben der Exe liegt das Spiel (wie bei nfsu.exe), sonst die lokale Kopie .local/game neben .local/bin.
    // Worktrees ohne eigene Kopie: tools/validate.ps1 übergibt -data mit der Kopie des Hauptarbeitsbaums.
    o.data_dir = file_exists(path_join(exe, "Tracks/TRACKB1001.lzc")) ? exe : path_join(parent_dir(exe), "game");
    o.out_dir = path_join(parent_dir(exe), "validate");                             // .local/bin -> .local/validate
    o.scenario_dir = path_join(parent_dir(parent_dir(exe)), "validate/scenarios");  // Quellbaum: validate/scenarios
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error(a + " braucht einen Wert");
            return argv[++i];
        };
        if (a == "-data" || a == "--data")
            o.data_dir = value();
        else if (a == "--out")
            o.out_dir = value();
        else if (a == "--shard") {
            o.shard = parse_shard(value());
            o.sharded = true;
        } else if (a == "--only")
            o.only = value();
        else if (a == "--filter")
            o.filter = value();
        else if (a == "--scenarios")
            o.scenario_dir = value();
        else if (a == "--scenario") {
            o.scenario_file = value();
            o.only = "scenarios";
        } else if (a == "--size") {
            const std::string v = value();
            if (std::sscanf(v.c_str(), "%dx%d", &o.width, &o.height) != 2 || o.width < 16 || o.height < 16)
                throw std::runtime_error("--size erwartet BREITExHÖHE, bekommen: " + v);
        } else if (a == "--views")
            o.views = std::max(1, std::atoi(value().c_str()));
        else if (a == "--points")
            o.points = std::max(1, std::atoi(value().c_str()));
        else if (a == "--merge")
            o.merge = true;
        else if (a == "--list")
            o.list = true;
        else if (a == "--help" || a == "-h")
            o.help = true;
        else
            throw std::runtime_error("unbekannte Option: " + a);
    }
    return o;
}

bool wanted(const Options& o, const std::string& kind) {
    return ("," + o.only + ",").find("," + kind + "s,") != std::string::npos;
}

std::vector<WorkItem> plan(const Options& o) {
    std::vector<WorkItem> items;
    if (wanted(o, "file"))
        for (const std::string& f : find_chunk_files(o.data_dir)) items.push_back({"file", f});
    if (wanted(o, "car"))
        for (const std::string& c : find_cars(o.data_dir)) items.push_back({"car", c});
    if (wanted(o, "track"))
        for (const std::string& t : find_tracks(o.data_dir)) items.push_back({"track", t});
    if (wanted(o, "scenario")) {
        std::vector<std::string> files;
        if (!o.scenario_file.empty())
            files.push_back(o.scenario_file);
        else
            files = list_files(o.scenario_dir, "*.txt");
        for (const std::string& f : files) items.push_back({"scenario", load_scenario(f).name, f});
    }
    std::vector<WorkItem> out;
    for (size_t k = 0; k < items.size(); ++k) {
        if (!o.filter.empty() && to_lower(items[k].id()).find(to_lower(o.filter)) == std::string::npos) continue;
        out.push_back(items[k]);
    }
    // Erst filtern, dann aufteilen: jede Scheibe sieht dieselbe Liste.
    std::vector<WorkItem> mine;
    for (size_t k = 0; k < out.size(); ++k)
        if (in_shard(k, o.shard)) mine.push_back(out[k]);
    return mine;
}

std::string now_text() {
    SYSTEMTIME t;
    GetLocalTime(&t);
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%04d-%02d-%02d %02d:%02d:%02d", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute,
                  t.wSecond);
    return buf;
}

class Clock {
public:
    Clock() {
        QueryPerformanceFrequency(&freq_);
        QueryPerformanceCounter(&start_);
    }
    double ms() const {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return 1000.0 * double(now.QuadPart - start_.QuadPart) / double(freq_.QuadPart);
    }

private:
    LARGE_INTEGER freq_, start_;
};

std::string file_name_part(const std::string& s) {
    std::string out;
    for (char c : s) out += (std::isalnum(static_cast<unsigned char>(c)) || c == '-' || c == '_') ? c : '_';
    return out;
}

// Ein Lauf: schreibt Ergebnissätze, führt Arbeitsschritte aus.
class Validator {
public:
    Validator(const Options& opt, RecordWriter& out) : opt_(opt), out_(out) {}

    void run(const std::vector<WorkItem>& items) {
        const std::string shard = std::to_string(opt_.shard.index) + "/" + std::to_string(opt_.shard.count);
        out_.write({"run", shard, opt_.data_dir, now_text()});
        Clock total;
        if (opt_.shard.index == 0 && wanted(opt_, "file")) {
            for (const std::string& m : listed_but_missing(opt_.data_dir))
                out_.write({"issue", "warnung", "inventar", "in filelist.txt genannt, fehlt in der Kopie: " + m});
        }
        for (const WorkItem& item : items) {
            current_ = item.id();
            std::printf("%s\n", current_.c_str());
            std::fflush(stdout);
            out_.write({"begin", current_});
            Clock clock;
            bool ok = true;
            try {
                ok = run_item(item);
            } catch (const NoDeviceError&) {
                throw;  // ohne Gerät ist jeder weitere Bildschritt zwecklos
            } catch (const std::exception& e) {
                issue("fehler", e.what());
                ok = false;
            }
            out_.write({"end", current_, ok ? "1" : "0", std::to_string(int(clock.ms()))});
        }
        stage_.reset();
        gfx_.reset();
        char secs[32];
        std::snprintf(secs, sizeof(secs), "%.1f", total.ms() / 1000.0);
        out_.write({"done", shard, secs});
    }

private:
    void issue(const std::string& severity, const std::string& message) {
        out_.write({"issue", severity, current_, message});
        if (severity == "fehler") failed_ = true;
    }
    void stat(const std::string& key, const std::string& value) { out_.write({"stat", current_, key, value}); }

    bool run_item(const WorkItem& item) {
        failed_ = false;
        if (item.kind == "file") return run_file(item.name);
        Scenario s = item.kind == "car"     ? car_scenario(item.name, opt_.views)
                     : item.kind == "track" ? track_scenario(item.name, opt_.points)
                                            : load_scenario(item.path);
        run_scenario(s);
        return !failed_;
    }

    bool run_file(const std::string& rel) {
        const FileCheck r = check_chunk_file(opt_.data_dir, rel);
        for (const Issue& i : r.issues) issue(severity_name(i.severity), i.message);
        auto n = [](uint64_t v) { return std::to_string(v); };
        out_.write({"file", r.path, n(r.size), r.compressed ? "1" : "0", n(r.unpacked), n(r.chunks),
                    n(uint64_t(r.max_depth)), n(r.textures), n(r.solids), n(r.sections), n(r.placements),
                    n(r.route_nodes), r.ok() ? "1" : "0"});
        std::string ids;
        char buf[40];
        for (const auto& [id, count] : r.chunk_ids) {
            std::snprintf(buf, sizeof(buf), "%s%x=%u", ids.empty() ? "" : ",", id, unsigned(count));
            ids += buf;
        }
        out_.write({"ids", r.path, ids});
        if (!r.texture_hashes.empty()) {
            std::string tex;
            for (uint32_t h : r.texture_hashes) {
                std::snprintf(buf, sizeof(buf), "%s%08x", tex.empty() ? "" : ",", h);
                tex += buf;
            }
            out_.write({"tex", r.path, tex});
        }
        return r.ok();
    }

    Stage& stage() {
        if (!gfx_) {
            gfx_ = std::make_unique<Offscreen>(opt_.width, opt_.height);
            validate::StageEvents ev;
            ev.issue = [this](const std::string& s, const std::string& m) { issue(s, m); };
            ev.stat = [this](const std::string& k, const std::string& v) { stat(k, v); };
            ev.missing_texture = [this](uint32_t hash, const std::string& name) {
                char buf[16];
                std::snprintf(buf, sizeof(buf), "%08x", hash);
                out_.write({"missing", current_, buf, name});
            };
            stage_ = std::make_unique<Stage>(*gfx_, opt_.data_dir, ev);
        }
        return *stage_;
    }

    void run_scenario(const Scenario& s) {
        // Jedes Szenario beginnt mit leerer Bühne, nur die Stadt bleibt zwischengespeichert (Stage::load_track).
        Stage& st = stage();
        st.reset();
        double last_coverage = 0, sim_time = 0;
        const std::string prefix = file_name_part(s.name);

        ScenarioRunner runner;
        runner.add_command("load car", 1, 1, "load car <NAME>",
                           [&](const ScenarioStep&, const std::vector<std::string>& a) { st.load_car(a[0]); });
        runner.add_command("load track", 1, 1, "load track <ID>",
                           [&](const ScenarioStep&, const std::vector<std::string>& a) { st.load_track(a[0]); });
        runner.add_command("unload", 0, 0, "unload",
                           [&](const ScenarioStep&, const std::vector<std::string>&) { st.unload(); });
        runner.add_command("camera node", 1, 1, "camera node <INDEX>",
                           [&](const ScenarioStep& step, const std::vector<std::string>& a) {
                               st.camera_node(int(scenario_number(step, a[0])));
                           });
        runner.add_command("camera route", 1, 1, "camera route <PROZENT>",
                           [&](const ScenarioStep& step, const std::vector<std::string>& a) {
                               st.camera_route(scenario_number(step, a[0]));
                           });
        runner.add_command("camera orbit", 2, 3, "camera orbit <GIER_GRAD> <NICK_GRAD> [ABSTANDSFAKTOR]",
                           [&](const ScenarioStep& step, const std::vector<std::string>& a) {
                               st.camera_orbit(float(scenario_number(step, a[0])), float(scenario_number(step, a[1])),
                                               a.size() > 2 ? float(scenario_number(step, a[2])) : 1.0f);
                           });
        runner.add_command("camera overview", 0, 0, "camera overview",
                           [&](const ScenarioStep&, const std::vector<std::string>&) { st.camera_overview(); });
        runner.add_command("camera at", 6, 6, "camera at <X> <Y> <Z> <ZIEL_X> <ZIEL_Y> <ZIEL_Z>",
                           [&](const ScenarioStep& step, const std::vector<std::string>& a) {
                               float v[6];
                               for (int k = 0; k < 6; ++k) v[k] = float(scenario_number(step, a[size_t(k)]));
                               st.camera_at({v[0], v[1], v[2]}, {v[3], v[4], v[5]});
                           });
        runner.add_command("wait", 1, 1, "wait <SEKUNDEN>",
                           [&](const ScenarioStep& step, const std::vector<std::string>& a) {
                               const int steps = int(std::lround(scenario_number(step, a[0]) / kSimStep));
                               for (int k = 0; k < steps; ++k) {
                                   for (const auto& update : st.updaters) update(kSimStep);
                                   sim_time += kSimStep;
                                   st.render();
                               }
                           });
        runner.add_command("shot", 1, 1, "shot <NAME>", [&](const ScenarioStep&, const std::vector<std::string>& a) {
            Clock clock;
            st.render();
            const validate::Image img = gfx_->capture();
            last_coverage = img.coverage(kClearRgb);
            const std::string rel = "img/" + prefix + "_" + file_name_part(a[0]) + ".png";
            if (!write_png(path_join(opt_.out_dir, rel), img.width, img.height, img.rgb))
                throw std::runtime_error("Bild nicht schreibbar: " + rel);
            char cov[32], ms[32];
            std::snprintf(cov, sizeof(cov), "%.2f", last_coverage);
            std::snprintf(ms, sizeof(ms), "%.0f", clock.ms());
            out_.write({"shot", current_, a[0], rel, cov, ms});
            if (last_coverage < kLowCoveragePercent)
                issue("fehler", "Bild " + a[0] + " fast leer (" + std::string(cov) + " % Deckung)");
        });
        runner.add_command(
            "expect", 3, 3, "expect <METRIK> <==|!=|<|<=|>|>=> <ZAHL>",
            [&](const ScenarioStep& step, const std::vector<std::string>& a) {
                double got = 0;
                if (a[0] == "coverage")
                    got = last_coverage;
                else if (a[0] == "time")
                    got = sim_time;
                else if (!st.metric(a[0], got))
                    throw ScenarioError("Zeile " + std::to_string(step.line) + ": unbekannte Metrik " + a[0]);
                const double want = scenario_number(step, a[2]);
                const std::string& op = a[1];
                const bool ok = op == "=="   ? got == want
                                : op == "!=" ? got != want
                                : op == "<"  ? got < want
                                : op == "<=" ? got <= want
                                : op == ">"  ? got > want
                                : op == ">=" ? got >= want
                                             : false;
                char buf[160];
                std::snprintf(buf, sizeof(buf), "Zeile %d: expect %s %s %g, ist %g", step.line, a[0].c_str(),
                              op.c_str(), want, got);
                if (!ok) issue("fehler", buf);
            });

        try {
            runner.run(s);
        } catch (const ScenarioError& e) {
            issue("fehler", e.what());
        }
        // Autos und Szenario-Zustand nicht in den nächsten Schritt mitnehmen; die Stadt bleibt im Cache.
        st.reset();
    }

    const Options& opt_;
    RecordWriter& out_;
    std::string current_;
    bool failed_ = false;
    std::unique_ptr<Offscreen> gfx_;
    std::unique_ptr<Stage> stage_;
};

// Rückgabe: Zahl der Fehler im Bericht (verletzte "expect"-Zeilen, Ladefehler).
size_t write_report(const std::string& out_dir, const std::vector<std::string>& result_files) {
    Report report;
    for (const std::string& f : result_files) report.add(read_records(f));
    report.finish();
    if (!write_text_file(path_join(out_dir, "report.json"), report.to_json()) ||
        !write_text_file(path_join(out_dir, "report.html"), report.to_html(kLowCoveragePercent)))
        throw std::runtime_error("Bericht nicht schreibbar in " + out_dir);
    std::printf("Bericht: %s (%u Dateien, %u Bilder, %u Fehler, %u Warnungen)\n",
                path_join(out_dir, "report.html").c_str(), unsigned(report.files.size()), unsigned(report.shot_count()),
                unsigned(report.count_issues("fehler")), unsigned(report.count_issues("warnung")));
    return report.count_issues("fehler");
}

void print_help() {
    std::printf(
        "nfsu_validate [-data <spiel>] [--out <ordner>] [--shard i/n] [--only files,cars,tracks,scenarios]\n"
        "              [--filter <text>] [--size 640x480] [--views 4] [--points 4] [--scenarios <ordner>]\n"
        "              [--scenario <datei>] [--list]\n"
        "nfsu_validate --merge [--out <ordner>]\n\nSzenario-Befehle:\n"
        "  load car <NAME> | load track <ID> | unload\n"
        "  camera node <INDEX> | camera route <PROZENT> | camera orbit <GIER> <NICK> [FAKTOR]\n"
        "  camera overview | camera at <X> <Y> <Z> <ZX> <ZY> <ZZ>\n"
        "  wait <SEKUNDEN> | shot <NAME> | expect <METRIK> <OP> <ZAHL>\n"
        "  Metriken: textures car_parts city_models city_placements city_sections route_nodes coverage time\n");
}

int run(int argc, char** argv) {
    const Options opt = parse_options(argc, argv);
    if (opt.help) {
        print_help();
        return 0;
    }
    create_directories(path_join(opt.out_dir, "img"));
    if (opt.merge) {
        const std::vector<std::string> files = list_files(opt.out_dir, "results-*.tsv");
        if (files.empty()) throw std::runtime_error("keine results-*.tsv in " + opt.out_dir);
        write_report(opt.out_dir, files);
        return 0;
    }
    const std::vector<WorkItem> items = plan(opt);
    if (opt.list) {
        for (const WorkItem& i : items) std::printf("%s\n", i.id().c_str());
        return 0;
    }
    const std::string suffix = std::to_string(opt.shard.index);
    log_open(path_join(opt.out_dir, "nfsu_validate-" + suffix + ".log"));
    const std::string results = path_join(opt.out_dir, "results-" + suffix + ".tsv");
    {
        RecordWriter out(results);
        Validator(opt, out).run(items);
    }
    // Ein einzelner Lauf (auch die Szenarien im Testprogramm) scheitert mit Exit 1, wenn der Bericht Fehler nennt;
    // Teilläufe (--shard) wertet erst --merge aus.
    if (!opt.sharded) return write_report(opt.out_dir, {results}) ? 1 : 0;
    return 0;
}

}  // namespace

int main(int argc, char** argv) {
    re::limit_memory("NFSU_TEST_MEM_MB");  // harte Speichergrenze (Handbuch 18)
    // Keine Fehlerdialoge: ein Absturz in einem Modul darf parallele Läufe nicht an einem Fenster festhalten.
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    try {
        return run(argc, argv);
    } catch (const NoDeviceError& e) {
        std::fprintf(stderr, "Kein D3D9-Gerät: %s\n", e.what());
        return kExitNoDevice;
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Fehler: %s\n", e.what());
        return 2;
    }
}
