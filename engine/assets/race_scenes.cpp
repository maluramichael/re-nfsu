#include "assets/race_scenes.h"

#include <stdexcept>

namespace nfsu {
namespace {

constexpr uint32_t kSceneChunk = 0x34035, kListsChunk = 0x34036, kObjectsChunk = 0x3b300;
constexpr size_t kSceneHeadSize = 0x7c, kMostCuts = 5, kObjectSize = 0xa0;

SceneFigure read_figure(ByteView r) {
    SceneFigure f;
    f.scene = r.read<int32_t>(0x0c);
    for (size_t i = 0; i < 16; ++i) f.place.m[i / 4][i % 4] = r.read<float>(0x10 + i * 4);
    f.model = r.read<uint32_t>(0x50);  // the next two are the smaller detail levels, always the same model
    f.reflection_model = r.read<uint32_t>(0x5c);
    f.clip = r.read<uint32_t>(0x8c);
    f.skeleton = r.read<uint32_t>(0x90);
    const float speed = r.read<float>(0x94);
    if (speed != 0) f.speed = speed;
    return f;
}

}  // namespace

std::optional<float> RaceScene::countdown_step() const {
    if (countdown_frame < 0 || race_frame <= countdown_frame || race_frame > frames) return std::nullopt;
    constexpr float kFramesPerSecond = 30, kDigits = 3;
    return float(race_frame - countdown_frame) / kFramesPerSecond / kDigits;
}

std::optional<RaceScene> load_race_scene(const ChunkFile& block) {
    std::optional<RaceScene> out;
    block.walk([&](const Chunk& c, int) {
        if (c.id != kSceneChunk) return;
        const ByteView head = c.payload;
        if (head.size < kSceneHeadSize) throw std::runtime_error(block.name() + ": head of a race scene too short");
        out = RaceScene();
        out->id = head.read<int32_t>(4);
        out->after_race = head.read<int32_t>(0x60) == 1;
        out->frames = head.read<int32_t>(0x64);
        out->race_frame = head.read<int32_t>(0x68);
        out->countdown_frame = head.read<int32_t>(0x6c);
        const size_t cuts = head.read<uint32_t>(8);
        if (cuts > kMostCuts) throw std::runtime_error(block.name() + ": race scene with too many cameras");
        for (size_t i = 0; i < cuts * 4; i += 4)
            out->cuts.push_back(
                {head.read<uint32_t>(0x20 + i), head.read<uint32_t>(0x34 + i), head.read<uint32_t>(0x48 + i)});
    });
    return out;
}

RaceSceneLists load_race_scene_lists(const ChunkFile& ingameb) {
    RaceSceneLists out;
    const size_t count = out.lists.size();
    ingameb.walk([&](const Chunk& c, int) {
        if (c.id != kListsChunk) return;
        // The lengths, room for the pointers the program fills in, then the ids of all lists.
        size_t at = count * 8;
        for (size_t i = 0; i < count; ++i) {
            const size_t length = c.payload.read<uint32_t>(i * 4);
            if (length > c.payload.size / 4)
                throw std::runtime_error(ingameb.name() + ": list of race scenes too long");
            out.lists[i].clear();
            for (size_t k = 0; k < length; ++k, at += 4) out.lists[i].push_back(c.payload.read<int32_t>(at));
        }
    });
    return out;
}

size_t start_scene_list(size_t racers, int position) {
    switch (racers) {
        case 1:
            return 9;
        case 2:
            return position == 2 ? 8 : 7;
        case 3:
            return position == 3 ? 4 : position == 2 ? 6 : 5;
        case 4:
            return position == 3 ? 0 : position == 2 ? 2 : position == 4 ? 3 : 1;
        default:
            return 1;
    }
}

std::vector<SceneFigure> load_scene_figures(const ChunkFile& trackb) {
    std::vector<SceneFigure> out;
    trackb.walk([&](const Chunk& c, int) {
        if (c.id != kObjectsChunk) return;
        const ByteView records = c.aligned_payload(trackb.bytes(), 0x10);
        for (size_t at = 0; at + kObjectSize <= records.size; at += kObjectSize) {
            const SceneFigure f = read_figure(records.sub(at, kObjectSize));
            if (f.skeleton != 0) out.push_back(f);  // the others are cars and props without bones
        }
    });
    return out;
}

}  // namespace nfsu
