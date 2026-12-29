#pragma once
// The scenes the game can show after a race.
#include <set>

#include "scene/crowd.h"

namespace nfsu::test {

inline std::set<int> all_end_scenes(const RaceSceneLists& lists) {
    std::set<int> scenes(lists.lists[kWonScenes].begin(), lists.lists[kWonScenes].end());
    scenes.insert(lists.lists[kLostScenes].begin(), lists.lists[kLostScenes].end());
    scenes.insert(*choose_end_scene(lists, {1301, 1, 1, 1}, 0));  // alone on the track, in no list
    return scenes;
}

}  // namespace nfsu::test
