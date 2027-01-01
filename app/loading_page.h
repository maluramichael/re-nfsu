#pragma once
// Shows the loading page (frontend/loading_screen.h) once before the program stands still: before the menu, before a
// race and when a race is taken down. It is presented outside the main loop and costs no time of the game.
#include <memory>

#include "frontend/loading_tips.h"
#include "mode.h"

namespace nfsu::app {

class LoadingPage {
public:
    // Never in hidden runs and those of the computer, nobody sees the page there. NFSU_LOADING_SHOT=<folder> (only for
    // tests, no switch) shows it anyway and saves every page as loading_<n>.bmp.
    LoadingPage(Context& ctx, bool player_watches);
    ~LoadingPage();
    LoadingPage(const LoadingPage&) = delete;
    LoadingPage& operator=(const LoadingPage&) = delete;
    LoadingPage(LoadingPage&&) = delete;
    LoadingPage& operator=(LoadingPage&&) = delete;

    // Call it while the old mode still exists, before next is made.
    void show_before(const ModeRequest& next);

private:
    struct Drawing;
    // What the original would hold in memory. A movie changes nothing there: it plays inside the menu.
    enum class Loaded { Nothing, FrontEnd, Track };

    const frontend::LoadingTipPage* choose_tip(const ModeRequest& race);
    void draw(const frontend::LoadingTipPage* tip);

    Context& ctx_;
    std::string shot_folder_;
    bool enabled_;
    int pages_ = 0;
    Loaded loaded_ = Loaded::Nothing;
    frontend::LoadingTips tips_;
    std::unique_ptr<Drawing> drawing_;  // from the first page on
};

}  // namespace nfsu::app
