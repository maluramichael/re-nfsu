// Validierungsbausteine (engine/validation): Ergebnisformat, Szenario-Parser, PNG, Bestand und Dateiprüfung
// gegen echte Spieldateien.
#include <stdexcept>
#include <string>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "temp_folder.h"
#include "validation/file_check.h"
#include "validation/inventory.h"
#include "validation/png.h"
#include "validation/records.h"
#include "validation/report.h"
#include "validation/scenario.h"

using namespace nfsu;
using namespace nfsu::validation;
using nfsu::test::check;

NFSU_TEST(validation_records_roundtrip) {
    const Record r = {"issue", "fehler", "file:Cars/RX7/GEOMETRY.BIN", "Tab\there, Zeile\nzwei, Rückstrich \\ ende"};
    const Record back = parse_record(format_record(r));
    check(back == r, "Ergebnissatz: Felder mit Tab, Umbruch und Rückstrich überstehen Hin und Zurück");
    check(format_record(r).find('\n') == std::string::npos, "Ergebnissatz: eine Zeile");
}

NFSU_TEST(validation_record_writer) {
    const nfsu::test::TempFolder dir("nfsu_test_records");
    const std::string path = dir.file("records.txt");
    {
        RecordWriter writer(path);
        writer.write({"run", "0/1", "x"});
        writer.write({"issue", "tab\there"});
    }
    const std::vector<Record> records = read_records(path);
    check(records.size() == 2 && records[0] == Record({"run", "0/1", "x"}) &&
              records[1] == Record({"issue", "tab\there"}),
          "RecordWriter: records survive write and read");

    bool open_failed = false;
    try {
        const RecordWriter bad(dir.file("missing/records.txt"));
    } catch (const std::runtime_error& e) {
        open_failed = std::string(e.what()).find("Ergebnisdatei") != std::string::npos;
    }
    check(open_failed, "RecordWriter: unwritable file throws with a message");
#ifdef __linux__
    bool write_failed = false;
    try {
        RecordWriter full("/dev/full");
        full.write({"issue", "x"});
    } catch (const std::runtime_error&) {
        write_failed = true;
    }
    check(write_failed, "RecordWriter: write failure is reported");
#endif
}

NFSU_TEST(validation_shard) {
    const Shard s = parse_shard("1/3");
    check(s.index == 1 && s.count == 3, "--shard 1/3 gelesen");
    size_t mine = 0;
    for (size_t k = 0; k < 10; ++k) mine += in_shard(k, s);
    check(mine == 3, "Scheibe 1/3 bekommt 3 von 10 Schritten (1, 4, 7)");
    bool threw = false;
    try {
        parse_shard("3/3");
    } catch (const std::exception&) {
        threw = true;
    }
    check(threw, "--shard 3/3 abgelehnt");
}

NFSU_TEST(validation_scenario_parse) {
    const Scenario s =
        parse_scenario("# Kopf\nload track 1001\n\n  camera node 10   # Start\nshot start\nfoo bar\n", "t");
    check(s.steps.size() == 4, "Szenario: 4 Schritte ohne Kommentare und Leerzeilen");
    check(s.steps[1].line == 4 && s.steps[1].tokens.size() == 3,
          "Szenario: Zeilennummer und Wörter von 'camera node 10'");

    ScenarioRunner runner;
    int loads = 0;
    runner.add_command("load track", 1, 1, "load track <ID>",
                       [&](const ScenarioStep&, const std::vector<std::string>& a) { loads += a[0] == "1001"; });
    runner.add_command("camera node", 1, 1, "camera node <I>",
                       [](const ScenarioStep&, const std::vector<std::string>&) {});
    runner.add_command("shot", 1, 1, "shot <NAME>", [](const ScenarioStep&, const std::vector<std::string>&) {});
    const std::vector<std::string> errors = runner.check(s);
    check(errors.size() == 1 && errors[0].find("Zeile 6") == 0,
          "Szenario: unbekannter Befehl mit Zeilennummer gemeldet");

    const Scenario ok = parse_scenario("load track 1001\ncamera node 3\nshot a\n", "ok");
    runner.run(ok);
    check(loads == 1, "Szenario: Zweiwortbefehl 'load track' bekommt nur das Argument");

    bool threw = false;
    try {
        runner.run(parse_scenario("shot\n", "kaputt"));
    } catch (const ScenarioError& e) {
        threw = std::string(e.what()).find("Argumentzahl") != std::string::npos;
    }
    check(threw, "Szenario: falsche Argumentzahl wird vor dem Lauf erkannt");

    const Scenario car = car_scenario("RX7", 4);
    size_t shots = 0;
    for (const ScenarioStep& st : car.steps) shots += st.tokens[0] == "shot";
    check(shots == 5, "Auto-Szenario: 4 Ansichten plus eine von oben");
}

NFSU_TEST(validation_png) {
    // Bekannte Prüfsummen: CRC32 von "IEND" steht in jeder PNG-Datei, Adler-32 von "Wikipedia" (RFC-1950-Beispiel).
    const uint8_t iend[] = {'I', 'E', 'N', 'D'};
    check(crc32(iend, 4) == 0xae426082u, "CRC32(\"IEND\") = 0xAE426082");
    const std::string wiki = "Wikipedia";
    check(adler32(reinterpret_cast<const uint8_t*>(wiki.data()), wiki.size()) == 0x11e60398u,
          "Adler-32(\"Wikipedia\") = 0x11E60398");

    std::vector<uint8_t> rgb(64 * 32 * 3);
    for (size_t i = 0; i < rgb.size(); ++i) rgb[i] = uint8_t((i / 3) % 64 < 32 ? 200 : i % 7);
    const std::vector<uint8_t> png = encode_png(64, 32, rgb);
    check(png.size() > 57 && png[0] == 0x89 && png[1] == 'P' && png[12] == 'I' && png[15] == 'R',
          "PNG: Signatur und IHDR");
    check(png.size() < rgb.size(), "PNG: kleiner als die Rohdaten (" + std::to_string(png.size()) + " Byte)");
}

NFSU_TEST_DATA(validation_inventory) {
    const std::vector<std::string> files = find_chunk_files(game_dir);
    bool rx7 = false;
    for (const std::string& f : files) rx7 |= f == "Cars/RX7/GEOMETRY.BIN";
    check(rx7, "Bestand: " + std::to_string(files.size()) + " Chunk-Dateien, darunter Cars/RX7/GEOMETRY.BIN");
    const std::vector<std::string> cars = find_cars(game_dir);
    check(cars.size() >= 30, "Bestand: " + std::to_string(cars.size()) + " Autoordner mit GEOMETRY.BIN");

    // TRACKB1001 0x34108 nennt die Größe von STREAML1RA.BUN: 0x581d4c0 (Caliko06 docs/re/assets.md).
    const TrackFiles t = resolve_track(game_dir, "1001");
    check(t.stream_size == 0x581d4c0u, "TRACKB1001: Größe der STREAM-Datei laut 0x34108 = 0x581d4c0");
    check(t.stream.find("STREAML1RA.BUN") != std::string::npos,
          "TRACKB1001: STREAM-Datei über die Größe gefunden: " + t.stream);
    check(t.stream_overlay.empty(), "TRACKB1001: STREAML1RA_1001.BUN hat 0 Byte, kein Streckenteil");
}

NFSU_TEST_DATA(validation_file_check) {
    const FileCheck rx7 = check_chunk_file(game_dir, "Cars/RX7/GEOMETRY.BIN");
    check(rx7.ok() && rx7.solids == 399, "Dateiprüfung RX7: " + std::to_string(rx7.solids) + " Solids, ohne Fehler");
    const FileCheck track = check_chunk_file(game_dir, "Tracks/TRACKB1001.lzc");
    check(track.compressed && track.route_nodes >= 10,
          "Dateiprüfung TRACKB1001: JDLZ, " + std::to_string(track.route_nodes) + " Routenknoten");
    const FileCheck missing = check_chunk_file(game_dir, "Cars/GIBTESNICHT/GEOMETRY.BIN");
    check(!missing.ok(), "Dateiprüfung: fehlende Datei wird Fehler statt Ausnahme");

    Report report;
    report.add(
        {{"run", "0/1", "x", "t"}, {"begin", "file:a"}, {"issue", "warnung", "file:a", "w"}, {"begin", "car:B"}});
    report.finish();
    check(report.count_issues("fehler") == 3 && report.count_issues("warnung") == 1,
          "Bericht: zwei Schritte ohne Ende und die Instanz ohne Abschluss werden Fehler");
}
