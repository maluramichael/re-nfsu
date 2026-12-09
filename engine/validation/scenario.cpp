#include "validation/scenario.h"

#include <cstdio>
#include <cstdlib>

#include "core/file.h"

namespace nfsu::validation {
namespace {

std::string where(const ScenarioStep& step) {
    return "Zeile " + std::to_string(step.line) + " (" + step.text + ")";
}

std::string trim(const std::string& s) {
    const size_t a = s.find_first_not_of(" \t\r");
    if (a == std::string::npos) return {};
    const size_t b = s.find_last_not_of(" \t\r");
    return s.substr(a, b - a + 1);
}

}  // namespace

Scenario parse_scenario(const std::string& text, const std::string& name) {
    Scenario s;
    s.name = name;
    int line_no = 0;
    size_t pos = 0;
    while (pos <= text.size()) {
        const size_t nl = text.find('\n', pos);
        std::string line = text.substr(pos, nl == std::string::npos ? std::string::npos : nl - pos);
        pos = nl == std::string::npos ? text.size() + 1 : nl + 1;
        ++line_no;
        const size_t hash = line.find('#');
        if (hash != std::string::npos) line.erase(hash);
        line = trim(line);
        if (line.empty()) continue;
        ScenarioStep step;
        step.line = line_no;
        step.text = line;
        size_t i = 0;
        while (i < line.size()) {
            while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) ++i;
            const size_t start = i;
            while (i < line.size() && line[i] != ' ' && line[i] != '\t') ++i;
            if (i > start) step.tokens.push_back(line.substr(start, i - start));
        }
        s.steps.push_back(std::move(step));
    }
    return s;
}

Scenario load_scenario(const std::string& path) {
    const std::vector<uint8_t> bytes = read_file(path);
    std::string name = path.substr(path.find_last_of("\\/") + 1);
    const size_t dot = name.find_last_of('.');
    if (dot != std::string::npos) name.erase(dot);
    return parse_scenario(std::string(bytes.begin(), bytes.end()), name);
}

double scenario_number(const ScenarioStep& step, const std::string& arg) {
    char* end = nullptr;
    const double v = std::strtod(arg.c_str(), &end);
    if (arg.empty() || *end != 0) throw ScenarioError(where(step) + ": keine Zahl: " + arg);
    return v;
}

void ScenarioRunner::add_command(const std::string& name, int min_args, int max_args, const std::string& usage,
                                 Handler handler) {
    commands_[name] = Command{min_args, max_args, usage, std::move(handler)};
}

const ScenarioRunner::Command* ScenarioRunner::resolve(const ScenarioStep& step, size_t& consumed) const {
    if (step.tokens.size() >= 2) {
        auto it = commands_.find(step.tokens[0] + " " + step.tokens[1]);
        if (it != commands_.end()) {
            consumed = 2;
            return &it->second;
        }
    }
    auto it = commands_.find(step.tokens[0]);
    if (it == commands_.end()) return nullptr;
    consumed = 1;
    return &it->second;
}

std::vector<std::string> ScenarioRunner::check(const Scenario& s) const {
    std::vector<std::string> errors;
    for (const ScenarioStep& step : s.steps) {
        size_t consumed = 0;
        const Command* cmd = resolve(step, consumed);
        if (!cmd) {
            errors.push_back(where(step) + ": unbekannter Befehl");
            continue;
        }
        const int n = int(step.tokens.size() - consumed);
        if (n < cmd->min_args || (cmd->max_args >= 0 && n > cmd->max_args))
            errors.push_back(where(step) + ": falsche Argumentzahl, Aufruf: " + cmd->usage);
    }
    return errors;
}

void ScenarioRunner::run(const Scenario& s) const {
    const std::vector<std::string> errors = check(s);
    if (!errors.empty()) throw ScenarioError(errors.front());
    for (const ScenarioStep& step : s.steps) {
        size_t consumed = 0;
        const Command* cmd = resolve(step, consumed);
        const std::vector<std::string> args(step.tokens.begin() + std::ptrdiff_t(consumed), step.tokens.end());
        try {
            cmd->handler(step, args);
        } catch (const ScenarioError&) {
            throw;
        } catch (const std::exception& e) {
            throw ScenarioError(where(step) + ": " + e.what());
        }
    }
}

std::vector<std::string> ScenarioRunner::usage() const {
    std::vector<std::string> out;
    out.reserve(commands_.size());
    for (const auto& [name, cmd] : commands_) out.push_back(cmd.usage);
    return out;
}

Scenario car_scenario(const std::string& car, int views) {
    std::string text = "load car " + car + "\nexpect car_parts > 0\n";
    char line[128];
    for (int k = 0; k < views; ++k) {
        const int yaw = (30 + k * 360 / (views > 0 ? views : 1)) % 360;
        std::snprintf(line, sizeof(line), "camera orbit %d 15\nshot w%03d\n", yaw, yaw);
        text += line;
    }
    text += "camera orbit 30 70\nshot oben\n";
    return parse_scenario(text, "car-" + car);
}

Scenario track_scenario(const std::string& track_id, int points) {
    std::string text = "load track " + track_id + "\nexpect route_nodes >= 2\ncamera overview\nshot gesamt\n";
    char line[128];
    for (int k = 0; k < points; ++k) {
        const int percent = k * 100 / (points > 0 ? points : 1);
        std::snprintf(line, sizeof(line), "camera route %d\nshot route%03d\n", percent, percent);
        text += line;
    }
    return parse_scenario(text, "track-" + track_id);
}

}  // namespace nfsu::validation
