#pragma once
// How the picture looks: as in the original, or with what newer graphics cards can do on top (docs/enhanced-look.md).
// On its own, so that nfsu.ini and the launcher need nothing else of the renderer.
#include <algorithm>
#include <array>
#include <optional>
#include <string_view>

namespace nfsu::render {

enum class Look { Original, Enhanced };

// The names in nfsu.ini and of -look, in the order of the enum.
inline constexpr std::array<const char*, 2> kLookNames = {"original", "enhanced"};

constexpr const char* look_name(Look look) {
    return kLookNames[static_cast<size_t>(look)];
}

inline std::optional<Look> parse_look(std::string_view name) {
    for (const Look look : {Look::Original, Look::Enhanced})
        if (name == look_name(look)) return look;
    return std::nullopt;
}

// How large the pictures of the wet road and of the rear view mirror are: they grow with the screen, so that they look
// as fine as at 640 x 480, or keep the size of the look.
enum class Reflections { Screen, Original };

// The names in nfsu.ini and of -reflections, in the order of the enum.
inline constexpr std::array<const char*, 2> kReflectionsNames = {"screen", "original"};

constexpr const char* reflections_name(Reflections reflections) {
    return kReflectionsNames[static_cast<size_t>(reflections)];
}

inline std::optional<Reflections> parse_reflections(std::string_view name) {
    for (const Reflections reflections : {Reflections::Screen, Reflections::Original})
        if (name == reflections_name(reflections)) return reflections;
    return std::nullopt;
}

// Edges of the off-screen pictures against the original. For the car cube map that is all, the road reflection and the
// rear view mirror are at least this large and may grow with the screen.
constexpr int picture_scale(Look look) {
    return look == Look::Enhanced ? 4 : 1;
}

struct PictureSize {
    int width = 0, height = 0;
};
constexpr bool operator==(PictureSize a, PictureSize b) {
    return a.width == b.width && a.height == b.height;
}

inline constexpr PictureSize kRoadReflectionSize = {320, 240};  // 0x408410
inline constexpr PictureSize kRearViewSize = {256, 64};         // target 0x71aaa0
inline constexpr int kOriginalScreenHeight = 480;

// The size of the look, whatever the screen.
constexpr PictureSize look_size(PictureSize original, Look look) {
    return {original.width * picture_scale(look), original.height * picture_scale(look)};
}

constexpr PictureSize larger(PictureSize a, PictureSize b) {
    return {std::max(a.width, b.width), std::max(a.height, b.height)};
}

// Half the screen in each direction, as at 640 x 480.
constexpr PictureSize road_reflection_size(Look look, Reflections reflections, PictureSize screen) {
    const PictureSize least = look_size(kRoadReflectionSize, look);
    if (reflections == Reflections::Original) return least;
    return larger(least, {screen.width / 2, screen.height / 2});
}

// Follows the height alone: on the screen the mirror is as wide as a 4:3 picture makes it.
constexpr PictureSize rear_view_size(Look look, Reflections reflections, PictureSize screen) {
    const PictureSize least = look_size(kRearViewSize, look);
    if (reflections == Reflections::Original) return least;
    const int height = (kRearViewSize.height * screen.height + kOriginalScreenHeight / 2) / kOriginalScreenHeight;
    return larger(least, {height * kRearViewSize.width / kRearViewSize.height, height});
}

}  // namespace nfsu::render
