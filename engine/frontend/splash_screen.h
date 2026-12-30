#pragma once
// The title page between the title film and the profile choice (LS_Splash_PC.fng, Speed.exe 1.4, constructor 0x4df1d0,
// messages 0x4df400). It takes no input until "Press enter to continue" appears. Without a key the title film starts
// again. The flow (start_flow.cpp) decides what follows.
#include "frontend/feng_player.h"
#include "frontend/screen.h"

namespace nfsu::frontend {

class SplashScreen {
public:
    // The script "appear" of the page locks the input of the menus (message 0x5d4ce32d) and frees it at its end
    // (0x59bed120, handled at 0x4f0ba0). The song popup waits for the same moment (0x35f8620b).
    static constexpr double kLockedMs = 4800;
    static constexpr double kWaitMs = 30000;  // 0x6ccac0, counted from the opening of the page

    void open(PackagePlayer& page, Screen next);
    // true: nobody pressed a key, back to the title film. The waiting begins again then.
    [[nodiscard]] bool update(double dt_ms);

    bool locked() const { return shown_ms_ < kLockedMs; }
    Screen next() const { return next_; }

private:
    double shown_ms_ = 0;
    Screen next_ = Screen::MainMenu;
};

}  // namespace nfsu::frontend
