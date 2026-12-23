#pragma once
// What re-nfsu adds to the launcher of anvil ("Big Box", docs/launcher.md): one control per setting of nfsu.ini and
// per start switch of nfsu.exe, the game folder, the title picture and the colours. No window here, so nfsu_test
// drives it (tests/test_launcher.cpp).
#include <string>
#include <vector>

#include "re/launcher/box_view.h"

namespace nfsu::launcher {

re::launcher::Info info();
re::launcher::ui::Theme theme();

// Switches for a single start: on the command line, but never written to or read from launcher.ini. Remembered, they
// would make the next "Play" start invisibly or end by itself.
const std::vector<const char*>& one_time_switches();

class View : public re::launcher::ui::BoxView {
public:
    using BoxView::BoxView;

    // The name the engine stores a pressed key under (config/bindings.h), "" if it cannot be bound.
    std::string key_name(const re::launcher::ui::KeyInput& input) const override;
};

class Launcher : public re::launcher::Launcher {
public:
    using re::launcher::Launcher::Launcher;

    // What "Play" passes to nfsu.exe.
    std::vector<std::string> arguments() override;

protected:
    void declare() override;
    void loaded() override;
    void changed(const std::string& id) override;
    bool launcher_switch(const std::string& name, const std::function<std::string()>& next) override;
    std::string ini_path(const re::launcher::IniSpec& spec) const override;
    bool ini_allowed(size_t index) const override;
    std::string find_folder(const std::string& stored) override;
    re::launcher::FolderState check_folder(const std::string& folder) override;
    std::optional<std::string> read_value(const re::launcher::Control& control, const re::launcher::IniFile& ini,
                                          const re::launcher::IniRef& ref) override;
    bool write_value(const re::launcher::Control& control, re::launcher::IniFile& ini,
                     const std::string& ini_id) override;

private:
    std::string config_dir_;  // -config: both ini files and the log there instead of beside the launcher
};

}  // namespace nfsu::launcher
