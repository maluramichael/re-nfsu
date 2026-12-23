#include "validation/records.h"

#include <stdexcept>

#include "core/file.h"

namespace nfsu::validation {

std::string escape_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        switch (c) {
            case '\\':
                out += "\\\\";
                break;
            case '\t':
                out += "\\t";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            default:
                out += c;
        }
    }
    return out;
}

std::string unescape_field(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] != '\\' || i + 1 == s.size()) {
            out += s[i];
            continue;
        }
        const char n = s[++i];
        out += n == 't' ? '\t' : n == 'n' ? '\n' : n == 'r' ? '\r' : n;
    }
    return out;
}

std::string format_record(const Record& r) {
    std::string line;
    for (size_t i = 0; i < r.size(); ++i) {
        if (i) line += '\t';
        line += escape_field(r[i]);
    }
    return line;
}

Record parse_record(const std::string& line) {
    Record r;
    size_t start = 0;
    for (;;) {
        const size_t tab = line.find('\t', start);
        r.push_back(unescape_field(line.substr(start, tab == std::string::npos ? std::string::npos : tab - start)));
        if (tab == std::string::npos) break;
        start = tab + 1;
    }
    return r;
}

std::vector<Record> read_records(const std::string& path) {
    const std::vector<uint8_t> bytes = read_file(path);
    std::vector<Record> out;
    std::string line;
    for (uint8_t b : bytes) {
        if (b == '\n') {
            if (!line.empty()) out.push_back(parse_record(line));
            line.clear();
        } else if (b != '\r') {
            line += static_cast<char>(b);
        }
    }
    if (!line.empty()) out.push_back(parse_record(line));  // letzte Zeile ohne Umbruch (Abbruch mitten im Schreiben)
    return out;
}

RecordWriter::RecordWriter(const std::string& path) : path_(path), file_(path) {
    if (!file_.is_open()) throw std::runtime_error("Ergebnisdatei nicht schreibbar: " + path);
}

RecordWriter::~RecordWriter() = default;

void RecordWriter::write(const Record& r) {
    const std::string line = format_record(r) + "\n";
    if (!file_.write(line.data(), line.size()) || !file_.flush())
        throw std::runtime_error("Ergebnisdatei nicht schreibbar: " + path_);
}

}  // namespace nfsu::validation
