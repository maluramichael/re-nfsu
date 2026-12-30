#pragma once
// Context help at the pointer (PCHelp::Init 0x41e4d0, PCHelp::UpdateMouseTooltip 0x41e670): PC_ContextHelp.fng is a
// permanent FEng package whose string object ContextHelp shows "PCHELP_<SL label name>" after the pointer rested for
// one second on a string object with flag 0x10. Any mouse movement starts the second again.
#include <cstdint>
#include <memory>
#include <vector>

#include "frontend/feng_package.h"
#include "frontend/feng_player.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "frontend/menu_mouse.h"

namespace nfsu::frontend {

class ContextHelp {
public:
    static constexpr double kHoverSeconds = 1.0;  // 0x6cc7bc

    // package: PC_ContextHelp.fng, nullptr disables the help.
    explicit ContextHelp(const FengPackage* package = nullptr);
    ContextHelp(const ContextHelp&) = delete;
    ContextHelp& operator=(const ContextHelp&) = delete;
    ContextHelp(ContextHelp&&) = delete;
    ContextHelp& operator=(ContextHelp&&) = delete;
    ~ContextHelp() = default;

    // pages: menu packages from front to back; the first object under the pointer wins.
    void update(const MenuPointer& pointer, const std::vector<const PackagePlayer*>& pages,
                const std::vector<Font>& fonts, const LanguageTable& language, double dt_seconds);

    bool visible() const { return visible_; }
    const PackagePlayer* player() const { return player_.get(); }

private:
    void hide();
    void place(const MenuPointer& pointer, const std::vector<Font>& fonts, const LanguageTable& language);

    std::unique_ptr<FengPackage> package_;
    std::unique_ptr<PackagePlayer> player_;
    int help_object_ = -1;
    const PackagePlayer* hover_page_ = nullptr;
    int hover_object_ = -1;
    double hover_seconds_ = 0;
    bool visible_ = false;
};

}  // namespace nfsu::frontend
