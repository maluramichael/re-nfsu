#include "validation/report.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <stdexcept>

#include "assets/chunk_ids.h"

namespace nfsu::validation {
namespace {

uint64_t to_u64(const Record& r, size_t i) {
    return i < r.size() ? std::strtoull(r[i].c_str(), nullptr, 10) : 0;
}
double to_double(const Record& r, size_t i) {
    return i < r.size() ? std::atof(r[i].c_str()) : 0;
}
const std::string& field(const Record& r, size_t i) {
    static const std::string empty;
    return i < r.size() ? r[i] : empty;
}

std::string json_string(const std::string& s) {
    std::string out = "\"";
    for (unsigned char c : s) {
        switch (c) {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                    out += buf;
                } else {
                    out += char(c);
                }
        }
    }
    return out + "\"";
}

std::string html(const std::string& s) {
    std::string out;
    for (char c : s) {
        switch (c) {
            case '<':
                out += "&lt;";
                break;
            case '>':
                out += "&gt;";
                break;
            case '&':
                out += "&amp;";
                break;
            case '"':
                out += "&quot;";
                break;
            default:
                out += c;
        }
    }
    return out;
}

std::string num(double v, int decimals = 0) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, v);
    return buf;
}

std::string hex_id(uint32_t id) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%08x", id);
    return buf;
}

// Welches Engine-Modul eine Chunk-Id liest (assets/chunk_ids.h); leer = noch kein Leser.
const char* reader_of(uint32_t id) {
    using namespace chunk_id;
    switch (id) {
        case TexturePack:
        case TexturePackHeaderContainer:
        case TexturePackHeader:
        case TexturePackHashIndex:
        case TexturePackStreams:
        case TextureRecords:
        case TextureGpuEntries:
        case TexturePackData:
        case TexturePackDataNode:
        case TexturePackPixels:
            return "assets/texture_pack";
        case SolidPack:
        case SolidList:
        case Solid:
        case SolidHeader:
        case SolidTextures:
        case SolidMaterials:
        case SolidMesh:
        case MeshHeader:
        case MeshVertices:
        case MeshGroups:
        case MeshIndices:
            return "assets/solid";
        case ScenerySection:
        case SceneryHeader:
        case SceneryModelSlots:
        case SceneryInstances:
            return "assets/scenery";
        case TrackPathNodes:
            return "assets/track";
        case 0x00034108:
            return "validation/inventory";
        case 0x00000000:
            return "(Füllung)";
        default:
            return "";
    }
}

int severity_rank(const std::string& s) {
    return s == "fehler" ? 0 : s == "warnung" ? 1 : 2;
}

std::string item_kind(const std::string& id) {
    return id.substr(0, id.find(':'));
}

}  // namespace

Report::Item& Report::item(const std::string& id) {
    for (Item& i : items)
        if (i.id == id) return i;
    items.push_back(Item{});
    items.back().id = id;
    return items.back();
}

void Report::add(const std::vector<Record>& records) {
    for (const Record& r : records) {
        const std::string& type = field(r, 0);
        if (type == "run") {
            runs.push_back(Run{field(r, 1), field(r, 2), field(r, 3), false, 0});
        } else if (type == "done") {
            for (Run& run : runs)
                if (run.shard == field(r, 1)) {
                    run.done = true;
                    run.seconds = to_double(r, 2);
                }
        } else if (type == "begin") {
            item(field(r, 1));
        } else if (type == "end") {
            Item& i = item(field(r, 1));
            i.ended = true;
            i.ok = field(r, 2) == "1";
            i.ms = to_double(r, 3);
        } else if (type == "file") {
            FileRow f;
            f.path = field(r, 1);
            f.size = to_u64(r, 2);
            f.compressed = field(r, 3) == "1";
            f.unpacked = to_u64(r, 4);
            f.chunks = to_u64(r, 5);
            f.depth = to_u64(r, 6);
            f.textures = to_u64(r, 7);
            f.solids = to_u64(r, 8);
            f.sections = to_u64(r, 9);
            f.placements = to_u64(r, 10);
            f.route_nodes = to_u64(r, 11);
            f.ok = field(r, 12) == "1";
            files.push_back(f);
        } else if (type == "ids") {
            const std::string& list = field(r, 2);
            size_t pos = 0;
            while (pos < list.size()) {
                size_t comma = list.find(',', pos);
                if (comma == std::string::npos) comma = list.size();
                const std::string entry = list.substr(pos, comma - pos);
                const size_t eq = entry.find('=');
                if (eq != std::string::npos) {
                    IdRow& row = chunk_ids[uint32_t(std::strtoul(entry.substr(0, eq).c_str(), nullptr, 16))];
                    row.count += std::strtoull(entry.substr(eq + 1).c_str(), nullptr, 10);
                    ++row.files;
                }
                pos = comma + 1;
            }
        } else if (type == "tex") {
            const std::string& list = field(r, 2);
            for (size_t pos = 0; pos < list.size();) {
                size_t comma = list.find(',', pos);
                if (comma == std::string::npos) comma = list.size();
                texture_files[uint32_t(std::strtoul(list.substr(pos, comma - pos).c_str(), nullptr, 16))].push_back(
                    field(r, 1));
                pos = comma + 1;
            }
        } else if (type == "missing") {
            missing_textures.push_back(
                {field(r, 1), field(r, 3), uint32_t(std::strtoul(field(r, 2).c_str(), nullptr, 16))});
        } else if (type == "issue") {
            issues.push_back({field(r, 1), field(r, 2), field(r, 3)});
        } else if (type == "shot") {
            item(field(r, 1)).shots.push_back({field(r, 2), field(r, 3), to_double(r, 4), to_double(r, 5)});
        } else if (type == "stat") {
            item(field(r, 1)).stats.push_back({field(r, 2), field(r, 3)});
        }
    }
}

void Report::finish() {
    for (const Item& i : items)
        if (!i.ended) issues.push_back({"fehler", i.id, "Schritt begonnen, aber nie beendet (Absturz oder Abbruch)"});
    for (const Run& r : runs)
        if (!r.done)
            issues.push_back({"fehler", "instanz " + r.shard, "Instanz ohne Abschluss (Absturz oder Abbruch)"});
    std::stable_sort(issues.begin(), issues.end(), [](const IssueRow& a, const IssueRow& b) {
        const int ra = severity_rank(a.severity), rb = severity_rank(b.severity);
        return ra != rb ? ra < rb : a.item < b.item;
    });
    std::sort(files.begin(), files.end(), [](const FileRow& a, const FileRow& b) { return a.path < b.path; });
    std::stable_sort(items.begin(), items.end(), [](const Item& a, const Item& b) { return a.id < b.id; });
}

std::vector<std::string> Report::files_with_texture(uint32_t hash) const {
    auto it = texture_files.find(hash);
    return it == texture_files.end() ? std::vector<std::string>{} : it->second;
}

size_t Report::count_issues(const std::string& severity) const {
    return size_t(
        std::count_if(issues.begin(), issues.end(), [&](const IssueRow& i) { return i.severity == severity; }));
}

size_t Report::shot_count() const {
    size_t n = 0;
    for (const Item& i : items) n += i.shots.size();
    return n;
}

std::string Report::to_json() const {
    uint64_t chunks = 0, textures = 0, solids = 0, sections = 0, placements = 0;
    size_t files_ok = 0;
    for (const FileRow& f : files) {
        chunks += f.chunks;
        textures += f.textures;
        solids += f.solids;
        sections += f.sections;
        placements += f.placements;
        files_ok += f.ok;
    }
    std::string j = "{\n  \"tool\": \"nfsu_validate\",\n  \"totals\": {";
    j += "\"files\": " + num(double(files.size())) + ", \"files_ok\": " + num(double(files_ok)) +
         ", \"chunks\": " + num(double(chunks)) + ", \"textures\": " + num(double(textures)) +
         ", \"solids\": " + num(double(solids)) + ", \"sections\": " + num(double(sections)) +
         ", \"placements\": " + num(double(placements)) + ", \"items\": " + num(double(items.size())) +
         ", \"shots\": " + num(double(shot_count())) + ", \"errors\": " + num(double(count_issues("fehler"))) +
         ", \"warnings\": " + num(double(count_issues("warnung"))) + "},\n  \"runs\": [";
    for (size_t k = 0; k < runs.size(); ++k) {
        const Run& r = runs[k];
        j += std::string(k ? "," : "") + "\n    {\"shard\": " + json_string(r.shard) +
             ", \"game_dir\": " + json_string(r.game_dir) + ", \"started\": " + json_string(r.started) +
             ", \"done\": " + (r.done ? "true" : "false") + ", \"seconds\": " + num(r.seconds, 1) + "}";
    }
    j += "\n  ],\n  \"issues\": [";
    for (size_t k = 0; k < issues.size(); ++k)
        j += std::string(k ? "," : "") + "\n    {\"severity\": " + json_string(issues[k].severity) +
             ", \"item\": " + json_string(issues[k].item) + ", \"message\": " + json_string(issues[k].message) + "}";
    j += "\n  ],\n  \"files\": [";
    for (size_t k = 0; k < files.size(); ++k) {
        const FileRow& f = files[k];
        j += std::string(k ? "," : "") + "\n    {\"path\": " + json_string(f.path) +
             ", \"size\": " + num(double(f.size)) + ", \"jdlz\": " + (f.compressed ? "true" : "false") +
             ", \"unpacked\": " + num(double(f.unpacked)) + ", \"chunks\": " + num(double(f.chunks)) +
             ", \"depth\": " + num(double(f.depth)) + ", \"textures\": " + num(double(f.textures)) +
             ", \"solids\": " + num(double(f.solids)) + ", \"sections\": " + num(double(f.sections)) +
             ", \"placements\": " + num(double(f.placements)) + ", \"route_nodes\": " + num(double(f.route_nodes)) +
             ", \"ok\": " + (f.ok ? "true" : "false") + "}";
    }
    j += "\n  ],\n  \"items\": [";
    for (size_t k = 0; k < items.size(); ++k) {
        const Item& i = items[k];
        j += std::string(k ? "," : "") + "\n    {\"id\": " + json_string(i.id) +
             ", \"ok\": " + (i.ok ? "true" : "false") + ", \"ended\": " + (i.ended ? "true" : "false") +
             ", \"ms\": " + num(i.ms) + ", \"stats\": {";
        for (size_t s = 0; s < i.stats.size(); ++s)
            j += std::string(s ? ", " : "") + json_string(i.stats[s].first) + ": " + json_string(i.stats[s].second);
        j += "}, \"shots\": [";
        for (size_t s = 0; s < i.shots.size(); ++s)
            j += std::string(s ? ", " : "") + "{\"name\": " + json_string(i.shots[s].name) +
                 ", \"image\": " + json_string(i.shots[s].image) + ", \"coverage\": " + num(i.shots[s].coverage, 2) +
                 "}";
        j += "]}";
    }
    j += "\n  ],\n  \"missing_textures\": [";
    for (size_t m = 0; m < missing_textures.size(); ++m) {
        const MissingTexture& t = missing_textures[m];
        j += std::string(m ? "," : "") + "\n    {\"item\": " + json_string(t.item) + ", \"hash\": \"" + hex_id(t.hash) +
             "\", \"name\": " + json_string(t.name) + ", \"found_in\": [";
        const std::vector<std::string> where = files_with_texture(t.hash);
        for (size_t w = 0; w < where.size(); ++w) j += std::string(w ? ", " : "") + json_string(where[w]);
        j += "]}";
    }
    j += "\n  ],\n  \"chunk_ids\": [";
    size_t k = 0;
    for (const auto& [id, row] : chunk_ids)
        j += std::string(k++ ? "," : "") + "\n    {\"id\": \"" + hex_id(id) +
             "\", \"count\": " + num(double(row.count)) + ", \"files\": " + num(double(row.files)) +
             ", \"reader\": " + json_string(reader_of(id)) + "}";
    j += "\n  ]\n}\n";
    return j;
}

std::string Report::to_html(double low_coverage) const {
    uint64_t chunks = 0, textures = 0, solids = 0, sections = 0, placements = 0;
    size_t files_ok = 0;
    for (const FileRow& f : files) {
        chunks += f.chunks;
        textures += f.textures;
        solids += f.solids;
        sections += f.sections;
        placements += f.placements;
        files_ok += f.ok;
    }
    std::string h =
        "<!doctype html>\n<html lang=\"de\"><head><meta charset=\"utf-8\">"
        "<meta name=\"viewport\" content=\"width=device-width, initial-scale=1\">"
        "<title>NFSU Validierung</title>\n<style>\n"
        ":root{--bg:#f6f7f9;--fg:#1b1f24;--muted:#5b6470;--card:#fff;--line:#d9dde3;--err:#c62828;--warn:#b26a00;--ok:#"
        "2e7d32}\n"
        "@media (prefers-color-scheme: "
        "dark){:root{--bg:#14171b;--fg:#e6e9ed;--muted:#9aa3ad;--card:#1d2127;--line:#2e343c;"
        "--err:#ff6b6b;--warn:#ffb74d;--ok:#81c784}}\n"
        "body{margin:0;padding:16px;background:var(--bg);color:var(--fg);font:14px/1.45 system-ui,Segoe "
        "UI,sans-serif}\n"
        "h1{font-size:22px;margin:0 0 4px}h2{font-size:17px;margin:28px 0 8px}h3{font-size:14px;margin:0 0 6px}\n"
        ".muted{color:var(--muted)}.err{color:var(--err)}.warn{color:var(--warn)}.ok{color:var(--ok)}\n"
        ".tiles{display:grid;grid-template-columns:repeat(auto-fill,minmax(130px,1fr));gap:8px}\n"
        ".tile{background:var(--card);border:1px solid var(--line);border-radius:8px;padding:8px 10px}\n"
        ".tile b{display:block;font-size:20px}\n"
        "table{border-collapse:collapse;width:100%;background:var(--card);font-size:13px}\n"
        "th,td{border-bottom:1px solid var(--line);padding:4px 8px;text-align:left;vertical-align:top}\n"
        "td.n,th.n{text-align:right;font-variant-numeric:tabular-nums}\n"
        ".scroll{overflow-x:auto}\n"
        ".group{background:var(--card);border:1px solid "
        "var(--line);border-radius:8px;padding:10px;margin-bottom:10px}\n"
        ".shots{display:grid;grid-template-columns:repeat(auto-fill,minmax(220px,1fr));gap:8px}\n"
        "figure{margin:0}figure img{width:100%;height:auto;display:block;border-radius:4px;border:2px solid "
        "transparent}\n"
        "figure.empty img{border-color:var(--err)}figcaption{font-size:12px;color:var(--muted)}\n"
        "details summary{cursor:pointer}\n"
        "</style></head><body>\n<h1>NFSU Validierung</h1>\n<p class=\"muted\">";
    for (const Run& r : runs)
        h += "Instanz " + html(r.shard) + ": " + html(r.started) + ", " + num(r.seconds, 1) + " s" +
             (r.done ? "" : " <span class=\"err\">ohne Abschluss</span>") + "<br>";
    if (!runs.empty()) h += "Spielverzeichnis: " + html(runs.front().game_dir);
    h += "</p>\n<div class=\"tiles\">";
    auto tile = [&](const std::string& label, const std::string& value, const char* cls = "") {
        h += "<div class=\"tile\"><b class=\"" + std::string(cls) + "\">" + value + "</b>" + label + "</div>";
    };
    tile("Dateien", num(double(files.size())));
    tile("Dateien fehlerfrei", num(double(files_ok)), files_ok == files.size() ? "ok" : "err");
    tile("Chunks", num(double(chunks)));
    tile("Texturen", num(double(textures)));
    tile("Solids", num(double(solids)));
    tile("Sektionen", num(double(sections)));
    tile("Platzierungen", num(double(placements)));
    tile("Bilder", num(double(shot_count())));
    tile("Fehler", num(double(count_issues("fehler"))), count_issues("fehler") ? "err" : "ok");
    tile("Warnungen", num(double(count_issues("warnung"))), count_issues("warnung") ? "warn" : "ok");
    h += "</div>\n";

    // Fehler und Warnungen offen, Hinweise (leere Dateien, Platzhalter) eingeklappt.
    auto issue_table = [&](bool info) {
        h += "<div class=\"scroll\"><table><tr><th>Schwere</th><th>Schritt</th><th>Meldung</th></tr>\n";
        for (const IssueRow& i : issues) {
            if ((i.severity == "info") != info) continue;
            const char* cls = i.severity == "fehler" ? "err" : i.severity == "warnung" ? "warn" : "muted";
            h += "<tr><td class=\"" + std::string(cls) + "\">" + html(i.severity) + "</td><td>" + html(i.item) +
                 "</td><td>" + html(i.message) + "</td></tr>\n";
        }
        h += "</table></div>\n";
    };
    h += "<h2>Befunde</h2>\n";
    const size_t infos = count_issues("info");
    if (issues.size() == infos)
        h += "<p class=\"ok\">keine Fehler, keine Warnungen</p>\n";
    else
        issue_table(false);
    if (infos) {
        h += "<details><summary>" + num(double(infos)) + " Hinweise</summary>\n";
        issue_table(true);
        h += "</details>\n";
    }

    h += "<h2>Bilder</h2>\n";
    for (const Item& i : items) {
        if (item_kind(i.id) == "file") continue;  // Dateiprüfungen stehen in der Tabelle unten
        h += "<div class=\"group\"><h3>" + html(i.id) + " <span class=\"" + (i.ok ? "ok" : "err") + "\">" +
             (i.ok ? "ok" : "fehlgeschlagen") + "</span> <span class=\"muted\">" + num(i.ms / 1000.0, 1) + " s";
        for (const auto& [key, value] : i.stats) h += ", " + html(key) + " " + html(value);
        h += "</span></h3>\n<div class=\"shots\">";
        for (const Shot& s : i.shots) {
            const bool empty = s.coverage < low_coverage;
            h += std::string("<figure") + (empty ? " class=\"empty\"" : "") + "><a href=\"" + html(s.image) +
                 "\"><img loading=\"lazy\" src=\"" + html(s.image) + "\" alt=\"" + html(s.name) +
                 "\"></a><figcaption>" + html(s.name) + ", Deckung " + num(s.coverage, 1) + " %" +
                 (empty ? " <span class=\"err\">leer</span>" : "") + "</figcaption></figure>";
        }
        h += "</div></div>\n";
    }

    if (!missing_textures.empty()) {
        h += "<h2>Fehlende Texturen</h2>\n<p class=\"muted\">Texturen gezeigter Teile, die in keinem geladenen Paket "
             "liegen, "
             "und wo die Dateiprüfung sie gefunden hat.</p>\n<div "
             "class=\"scroll\"><table><tr><th>Schritt</th><th>Hash</th>"
             "<th>Name</th><th>liegt in</th></tr>\n";
        for (const MissingTexture& t : missing_textures) {
            std::string where;
            for (const std::string& f : files_with_texture(t.hash)) where += (where.empty() ? "" : ", ") + html(f);
            h += "<tr><td>" + html(t.item) + "</td><td><code>" + hex_id(t.hash) + "</code></td><td>" + html(t.name) +
                 "</td><td>" + (where.empty() ? "<span class=\"warn\">in keiner geprüften Datei</span>" : where) +
                 "</td></tr>\n";
        }
        h += "</table></div>\n";
    }

    h += "<h2>Dateien</h2>\n<div class=\"scroll\"><table><tr><th>Datei</th><th class=\"n\">Bytes</th><th "
         "class=\"n\">entpackt</th>"
         "<th class=\"n\">Chunks</th><th class=\"n\">Tiefe</th><th class=\"n\">Texturen</th><th class=\"n\">Solids</th>"
         "<th class=\"n\">Sektionen</th><th class=\"n\">Platzierungen</th><th class=\"n\">Route</th><th>ok</th></tr>\n";
    for (const FileRow& f : files)
        h += "<tr><td>" + html(f.path) + "</td><td class=\"n\">" + num(double(f.size)) + "</td><td class=\"n\">" +
             (f.compressed ? num(double(f.unpacked)) : "") + "</td><td class=\"n\">" + num(double(f.chunks)) +
             "</td><td class=\"n\">" + num(double(f.depth)) + "</td><td class=\"n\">" + num(double(f.textures)) +
             "</td><td class=\"n\">" + num(double(f.solids)) + "</td><td class=\"n\">" + num(double(f.sections)) +
             "</td><td class=\"n\">" + num(double(f.placements)) + "</td><td class=\"n\">" +
             num(double(f.route_nodes)) + "</td><td class=\"" + (f.ok ? "ok\">ja" : "err\">nein") + "</td></tr>\n";
    h += "</table></div>\n";

    h += "<h2>Chunk-Ids</h2>\n<details><summary>" + num(double(chunk_ids.size())) +
         " verschiedene Ids, Leser laut Engine</summary><div class=\"scroll\"><table><tr><th>Id</th><th "
         "class=\"n\">Anzahl</th>"
         "<th class=\"n\">Dateien</th><th>Leser</th></tr>\n";
    for (const auto& [id, row] : chunk_ids)
        h += "<tr><td><code>" + hex_id(id) + "</code></td><td class=\"n\">" + num(double(row.count)) +
             "</td><td class=\"n\">" + num(double(row.files)) + "</td><td>" + html(reader_of(id)) + "</td></tr>\n";
    h += "</table></div></details>\n</body></html>\n";
    return h;
}

void write_text_file(const std::string& path, const std::string& text) {
    std::unique_ptr<FILE, int (*)(FILE*)> f(std::fopen(path.c_str(), "wb"), &std::fclose);
    if (!f || std::fwrite(text.data(), 1, text.size(), f.get()) != text.size())
        throw std::runtime_error("Datei nicht schreibbar: " + path);
}

}  // namespace nfsu::validation
