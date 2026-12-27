#include "audio/sound_random.h"

#include <algorithm>

namespace nfsu::audio {

int UnheardPicker::pick(int group, int count) {
    std::vector<bool>& heard = heard_[group];
    heard.resize(static_cast<size_t>(count));
    if (std::find(heard.begin(), heard.end(), false) == heard.end()) heard.assign(heard.size(), false);
    const auto unheard = static_cast<int>(std::count(heard.begin(), heard.end(), false));
    int left = random_.below((std::max)(unheard, 1));  // never 0 after the reset above
    size_t choice = 0;
    while (heard[choice] || left-- > 0) ++choice;
    heard[choice] = true;
    return static_cast<int>(choice);
}

}  // namespace nfsu::audio
