#pragma once
// Ergebnisdatei der Validierung: eine Zeile je Befund, Felder durch Tabulator getrennt.
// Jede Instanz (auch jede Scheibe bei --shard i/n) schreibt ihre eigene Datei und spült nach jeder Zeile,
// damit nach einem Absturz alles bis zum letzten begonnenen Arbeitsschritt erhalten bleibt.
// Zusammenführen und Bericht: validation/report.h.
#include <string>
#include <vector>

#include "core/file.h"

namespace nfsu::validation {

using Record =
    std::vector<std::string>;  // Feld 0 ist der Satztyp (run, begin, end, file, ids, issue, shot, stat, done)

// Maskiert Tabulator, Zeilenumbruch und Rückstrich, damit jedes Feld in eine Zeile passt.
std::string escape_field(const std::string& s);
std::string unescape_field(const std::string& s);

std::string format_record(const Record& r);
Record parse_record(const std::string& line);

// Liest alle Sätze einer Ergebnisdatei. Wirft, wenn die Datei nicht lesbar ist.
std::vector<Record> read_records(const std::string& path);

// Schreibt Sätze und spült nach jedem (RAII, schließt im Destruktor).
class RecordWriter {
public:
    explicit RecordWriter(const std::string& path);
    ~RecordWriter();
    RecordWriter(const RecordWriter&) = delete;
    RecordWriter& operator=(const RecordWriter&) = delete;

    void write(const Record& r);

private:
    std::string path_;
    nfsu::FileWriter file_;
};

}  // namespace nfsu::validation
