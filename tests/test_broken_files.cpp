// Broken game files must end in an exception, never in a crash, a read out of bounds or a giant allocation. The cases
// change bytes of files at random places, always the same ones (seeded). They find most with the sanitizers
// (docs/cpp-rules.md of anvil). NFSU_TEST_BROKEN_ROUNDS sets how often each file is changed.
#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <new>
#include <optional>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include "assets/animation_clip.h"
#include "assets/car_parts.h"
#include "assets/car_presets.h"
#include "assets/character_roster.h"
#include "assets/chunk.h"
#include "assets/chunk_ids.h"
#include "assets/collision.h"
#include "assets/collision_shape.h"
#include "assets/jdlz.h"
#include "assets/light_tree.h"
#include "assets/magazine_cover_data.h"
#include "assets/part_packages.h"
#include "assets/plane.h"
#include "assets/race_scenes.h"
#include "assets/road_network.h"
#include "assets/scenery.h"
#include "assets/scenery_flares.h"
#include "assets/scenery_lod.h"
#include "assets/skeleton.h"
#include "assets/solid.h"
#include "assets/solid_markers.h"
#include "assets/street_props.h"
#include "assets/style_rewards.h"
#include "assets/texture_flags.h"
#include "assets/texture_material.h"
#include "assets/texture_pack.h"
#include "assets/track.h"
#include "assets/track_data.h"
#include "assets/track_stream.h"
#include "assets/train.h"
#include "audio/sound_bank.h"
#include "audio/sound_patch.h"
#include "check.h"
#include "core/file.h"
#include "core/xorshift.h"
#include "frontend/feng_package.h"
#include "frontend/font.h"
#include "frontend/language.h"
#include "fx/particle_defs.h"
#include "fx/world_emitters.h"
#include "game/rubber_band.h"
#include "game/style_points.h"
#include "hud/track_map.h"
#include "media/ea_movie.h"
#include "media/mad_decoder.h"
#include "physics/car_info.h"
#include "physics/convex_hull.h"
#include "scene/camera_shake.h"
#include "scene/scene_playback.h"
#include "temp_folder.h"

using namespace nfsu;
using namespace nfsu::test;

namespace {

using Bytes = std::vector<uint8_t>;

struct ChunkReader {
    const char* name;
    std::function<void(const ChunkFile&)> read;
};

void play_animation_clips(const ChunkFile& f) {
    Pose pose(pose_channel::kPerBone * 35);
    for (const AnimationClip& clip : load_animation_clips(f)) clip.sample(double(clip.frames) / 2, pose);
}

void play_start_scene(const ChunkFile& f) {
    const std::optional<RaceScene> head = load_race_scene(f);
    if (!head) return;
    Skeleton root;
    root.name_hash = string_hash("ROOT");
    root.parents = {-1, 0};
    root.rest.assign(pose_channel::kPerBone * 2, 0.0f);
    const FlatGround ground(0);
    const auto scene = ScenePlayback::create({*head, {}, {root}, load_animation_clips(f)}, Mat4::identity(), ground);
    for (int i = 0; scene && i < 30; ++i) scene->update(0.25);
}

void run_world_emitters(const ChunkFile& f) {
    fx::ParticleSystem system;
    fx::WorldEmitters world(f, {}, system);
    if (world.emitters().empty()) return;
    const auto& m = world.emitters().front().transform.m;
    system.set_viewers({{m[3][0], m[3][1], m[3][2]}});
    for (int i = 0; i < 30; ++i) {
        world.update(1.0f / 60);
        system.update(1.0f / 60);
    }
}

void load_whole_train(const ChunkFile& f) {
    if (has_train(f)) (void)load_train(f, f);
}

void load_whole_plane(const ChunkFile& f) {
    if (const auto plane = find_plane(f)) (void)load_plane(f, *plane, f);
}

const std::vector<ChunkReader>& chunk_readers() {
    static const std::vector<ChunkReader> readers = {
        {"animation clips", play_animation_clips},
        {"skeletons", [](const ChunkFile& f) { load_skeletons(f); }},
        {"race scene", [](const ChunkFile& f) { load_race_scene(f); }},
        {"race scene lists", [](const ChunkFile& f) { load_race_scene_lists(f); }},
        {"start scene", play_start_scene},
        {"scene figures", [](const ChunkFile& f) { load_scene_figures(f); }},
        {"car parts", [](const ChunkFile& f) { CarPartDatabase::load(f); }},
        {"car types", [](const ChunkFile& f) { load_car_types(f); }},
        {"materials", [](const ChunkFile& f) { load_materials(f); }},
        {"car presets", [](const ChunkFile& f) { load_car_presets(f); }},
        {"collision shapes",
         [](const ChunkFile& f) {
             for (const CollisionShape& shape : load_collision_shapes(f))
                 ConvexHull::from_mesh(shape.points, shape.neighbours);
         }},
        {"train", load_whole_train},
        {"plane", load_whole_plane},
        {"characters", [](const ChunkFile& f) { CharacterRoster::load(f); }},
        {"collision", [](const ChunkFile& f) { CollisionData::load(f); }},
        {"magazine covers", [](const ChunkFile& f) { load_magazine_cover_data(f); }},
        {"road network", [](const ChunkFile& f) { load_road_network(f); }},
        {"scenery", [](const ChunkFile& f) { load_scenery_sections(f); }},
        {"lamp flares", [](const ChunkFile& f) { load_lamp_flares(f); }},
        {"light tree", [](const ChunkFile& f) { LightTree::load(f); }},
        {"scenery lods", [](const ChunkFile& f) { load_scenery_lods(f); }},
        {"solids", [](const ChunkFile& f) { load_solids(f); }},
        {"solid markers", [](const ChunkFile& f) { load_solid_markers(f); }},
        {"street props", [](const ChunkFile& f) { (void)load_street_props(f); }},
        {"style rewards", [](const ChunkFile& f) { load_style_rewards(f); }},
        {"texture alpha", [](const ChunkFile& f) { load_texture_alpha(f); }},
        {"texture materials", [](const ChunkFile& f) { load_texture_materials(f); }},
        {"texture animations", [](const ChunkFile& f) { load_texture_animations(f); }},
        {"textures", [](const ChunkFile& f) { load_texture_packs(f); }},
        {"track path", [](const ChunkFile& f) { load_track_path(f); }},
        {"track data", [](const ChunkFile& f) { load_track_data(f); }},
        {"track infos", [](const ChunkFile& f) { load_track_infos(f); }},
        {"career events", [](const ChunkFile& f) { load_career_events(f); }},
        {"upgrade prices", [](const ChunkFile& f) { load_upgrade_prices(f); }},
        {"part packages", [](const ChunkFile& f) { load_part_packages(f); }},
        {"track stream", [](const ChunkFile& f) { load_track_stream(f, 1201); }},
        {"menu packages", [](const ChunkFile& f) { frontend::load_feng_packages(f); }},
        {"fonts", [](const ChunkFile& f) { frontend::load_fonts(f); }},
        {"language", [](const ChunkFile& f) { frontend::LanguageTable::load(f); }},
        {"particles", [](const ChunkFile& f) { fx::load_particle_defs(f); }},
        {"world emitters", run_world_emitters},
        {"AI tuning", [](const ChunkFile& f) { load_racer_ai_tuning(f); }},
        {"style items", [](const ChunkFile& f) { load_style_items(f); }},
        {"car infos", [](const ChunkFile& f) { load_car_infos(f); }},
        {"camera shake", [](const ChunkFile& f) { load_camera_shake_presets(f); }},
        {"track map",
         [](const ChunkFile& f) {
             hud::TrackMapBounds bounds;
             hud::load_track_map_bounds(f, 1201, bounds);
         }},
    };
    return readers;
}

// An exception with a message is the right answer to a broken file. Running out of memory is not: then a size from
// the file was believed.
void expect_no_giant_allocation(const std::string& what, const std::function<void()>& read) {
    try {
        read();
    } catch (const std::bad_alloc&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::length_error&) {
        check(false, what + ": a size from the file was allocated unchecked");
    } catch (const std::exception&) {
        return;
    }
}

void read_with_all(const Bytes& bytes, const std::string& what) {
    const ChunkFile file = ChunkFile::from_bytes(bytes, what);
    for (const ChunkReader& r : chunk_readers())
        expect_no_giant_allocation(what + ", " + r.name, [&] { r.read(file); });
}

uint32_t below(uint32_t& state, size_t limit) {
    xorshift_next(state);
    return limit == 0 ? 0 : static_cast<uint32_t>((state >> 8) % limit);
}

// Overwrites a value of 1, 2 or 4 bytes with one that is likely to hurt: limits, small numbers, neighbours of the old.
void change_value(Bytes& bytes, size_t at, uint32_t& state) {
    static constexpr uint32_t kNasty[] = {0,      1,       2,          0x7f,       0xff,      0x7fff,
                                          0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xffffffff};
    static constexpr size_t kWidths[] = {1, 2, 4};
    const size_t width = (std::min)(kWidths[below(state, std::size(kWidths))], bytes.size() - at);
    uint32_t value = 0;
    std::memcpy(&value, bytes.data() + at, width);
    switch (below(state, 3)) {
        case 0:
            value = kNasty[below(state, std::size(kNasty))];
            break;
        case 1:
            value = xorshift_next(state);
            break;
        default:
            value += below(state, 9) - 4u;
            break;
    }
    std::memcpy(bytes.data() + at, &value, width);
}

int rounds(int normal) {
    const char* text = std::getenv("NFSU_TEST_BROKEN_ROUNDS");
    return text ? std::atoi(text) : normal;
}

// Changes one to four values, mostly in the first bytes of a chunk, where the counts and offsets are.
void read_changed_chunks(const std::string& path, int count) {
    const ChunkFile good = ChunkFile::load(path);
    const Bytes original(good.bytes().begin(), good.bytes().end());
    struct Place {
        size_t offset, size;
    };
    std::vector<Place> places;
    good.walk([&](const Chunk& c, int) {
        if (c.payload.size > 0) places.push_back({c.payload_offset(), c.payload.size});
    });
    uint32_t state = 0x1234567u;
    for (int round = 0; round < count; ++round) {
        Bytes bytes = original;
        for (uint32_t n = below(state, 4) + 1; n > 0; --n) {
            const Place& p = places[below(state, places.size())];
            const size_t reach = below(state, 2) == 0 ? (std::min)(p.size, size_t(0x80)) : p.size;
            change_value(bytes, p.offset + below(state, reach), state);
        }
        read_with_all(bytes, path + " round " + std::to_string(round));
    }
}

void read_changed_bytes(const std::string& path, int count, size_t reach,
                        const std::function<void(const Bytes&)>& read) {
    const Bytes original = read_file(path);
    uint32_t state = 0x7654321u;
    for (int round = 0; round < count; ++round) {
        Bytes bytes = original;
        for (uint32_t n = below(state, 4) + 1; n > 0; --n)
            change_value(bytes, below(state, (std::min)(reach, bytes.size())), state);
        if (below(state, 8) == 0) bytes.resize(below(state, bytes.size()));
        expect_no_giant_allocation(path + " round " + std::to_string(round), [&] { read(bytes); });
    }
}

void append(Bytes& bytes, uint32_t value) {
    const auto* p = reinterpret_cast<const uint8_t*>(&value);
    bytes.insert(bytes.end(), p, p + sizeof(value));
}

Bytes chunk(uint32_t id, const Bytes& payload) {
    Bytes out;
    append(out, id);
    append(out, static_cast<uint32_t>(payload.size()));
    out.insert(out.end(), payload.begin(), payload.end());
    return out;
}

bool throws(const std::function<void()>& run) {
    try {
        run();
    } catch (const std::runtime_error&) {
        return true;
    }
    return false;
}

constexpr uint32_t kKnownChunks[] = {
    0x00030201, 0x00030203, 0x00030210, 0x00030220, 0x00034101, 0x00034102, 0x00034103, 0x00034107,
    0x00034121, 0x00034122, 0x00034123, 0x00034124, 0x00034130, 0x00034131, 0x00034132, 0x00034133,
    0x00034134, 0x00034146, 0x00034148, 0x00034149, 0x0003414a, 0x00034151, 0x00034152, 0x00034154,
    0x00034201, 0x00034600, 0x00034603, 0x00034604, 0x00034605, 0x00034606, 0x00034a01, 0x00034a02,
    0x00034a03, 0x00034a08, 0x00039000, 0x00134011, 0x00134012, 0x00134013, 0x00134900, 0x00134b01,
    0x00134b02, 0x00134b03, 0x33310001, 0x33310002, 0x33310003, 0x33310004, 0x33310005, 0x33320001,
    0x33320002, 0x80135000, 0x00034035, 0x00034036, 0x0003b300, 0x00e34009, 0x00e34010,
};

}  // namespace

NFSU_TEST(broken_jdlz_size) {
    Bytes packed = {'J', 'D', 'L', 'Z', 2, 0x10, 0, 0};
    append(packed, 0xfffffff0u);  // unpacked size
    append(packed, 32);
    packed.resize(32);
    check(throws([&] { jdlz_decompress({packed.data(), packed.size()}); }),
          "a size the stream cannot reach is refused");
}

NFSU_TEST(broken_chunks_nested_too_deep) {
    constexpr uint32_t kDepth = 200000;
    Bytes bytes;
    for (uint32_t left = kDepth; left > 0; --left) {
        append(bytes, 0x80000001u);
        append(bytes, (left - 1) * 8);
    }
    const ChunkFile file = ChunkFile::from_bytes(bytes, "nested");
    check(throws([&] { file.walk([](const Chunk&, int) {}); }), "containers in containers without end are refused");
}

NFSU_TEST(broken_texture_pack_order) {
    for (const uint32_t id : {chunk_id::TexturePackStreams, chunk_id::TextureRecords, chunk_id::TextureGpuEntries}) {
        const ChunkFile file = ChunkFile::from_bytes(chunk(id, Bytes(0x100)), "records without a pack");
        check(throws([&] { load_texture_packs(file); }), "texture records in front of their pack are refused");
    }
}

// Needs no game data: every chunk the engine knows, filled with zeros, ones or random bytes, in many lengths.
NFSU_TEST(broken_chunks_of_every_kind) {
    uint32_t state = 0x2468ace1u;
    for (const uint32_t id : kKnownChunks) {
        for (const size_t size : {0u, 1u, 4u, 16u, 0x7cu, 0x100u, 0x1000u}) {
            read_with_all(chunk(id, Bytes(size, 0)), "zeros in chunk " + std::to_string(id));
            read_with_all(chunk(id, Bytes(size, 0xff)), "ones in chunk " + std::to_string(id));
            Bytes noise(size);
            std::generate(noise.begin(), noise.end(), [&] { return uint8_t(below(state, 256)); });
            read_with_all(chunk(id, noise), "noise in chunk " + std::to_string(id));
        }
    }
}

NFSU_TEST_DATA(broken_track_files) {
    read_changed_chunks(path_join(game_dir, "Tracks/TRACKB1201.lzc"), rounds(20));
}

NFSU_TEST_DATA(broken_global_files) {
    read_changed_chunks(path_join(game_dir, "Global/GlobalB.lzc"), rounds(10));
    read_changed_chunks(path_join(game_dir, "FrontEnd/FrontB.lzc"), rounds(4));
}

NFSU_TEST_DATA(broken_car_and_language_files) {
    read_changed_chunks(path_join(game_dir, "Cars/4DR_SEDAN/GEOMETRY.BIN"), rounds(60));
    read_changed_chunks(path_join(game_dir, "Cars/4DR_SEDAN/TEXTURES.BIN"), rounds(60));
    read_changed_chunks(path_join(game_dir, "Languages/English.bin"), rounds(20));
}

// The block of start scene 2302 with its clips, and the skeletons, cut out of their large files.
NFSU_TEST_DATA(broken_animation_files) {
    const TrackStream stream = load_track_stream(ChunkFile::load(path_join(game_dir, "Tracks/TRACKB1001.lzc")), 1001);
    const auto row =
        std::find_if(stream.rows.begin(), stream.rows.end(), [](const StreamRow& r) { return r.id == 2302; });
    check(row != stream.rows.end(), "TRACKB1001 has the block of start scene 2302");
    const TempFolder folder("nfsu_broken_animation");
    const auto read_changed = [&](const char* name, const std::function<bool(uint32_t)>& wanted, const Bytes& from) {
        Bytes parts;
        const ChunkFile file = ChunkFile::from_bytes(from, name);
        file.walk([&](const Chunk& c, int) {
            if (!wanted(c.id)) return;
            const ByteView data = c.aligned_payload(file.bytes(), 0x10);
            parts.resize(align_up(parts.size() + 8, 16) - 8);  // zeros are chunks without content
            Bytes padded(data.begin(), data.end());
            padded.resize(align_up(padded.size(), 16));
            const Bytes whole = chunk(c.id, padded);
            parts.insert(parts.end(), whole.begin(), whole.end());
        });
        const std::string path = folder.file(name);
        write_file(path, parts.data(), parts.size());
        check(!parts.empty(), std::string(name) + ": found the animation data");
        read_changed_chunks(path, rounds(300));
    };
    read_changed(
        "clips.bun", [](uint32_t id) { return id == 0xe34010 || id == 0x34035; },
        read_file_range(path_join(game_dir, "Tracks/STREAML1RA.BUN"), row->offset, row->size));
    const ChunkFile ingameb = ChunkFile::load(path_join(game_dir, "Global/INGAMEB.BUN"));
    read_changed(
        "skeletons.bun", [](uint32_t id) { return id == 0xe34009 || id == 0x34036; },
        Bytes(ingameb.bytes().begin(), ingameb.bytes().end()));
}

NFSU_TEST_DATA(broken_packed_files) {
    read_changed_bytes(path_join(game_dir, "Tracks/TRACKB1099.lzc"), rounds(20), size_t(-1),
                       [](const Bytes& b) { jdlz_decompress({b.data(), b.size()}); });
}

NFSU_TEST_DATA(broken_engine_sounds) {
    const std::string path = path_join(game_dir, "Sound/CAR_0/ENG_UG_0/C0U0_M0_ENG_MB.abk");
    read_changed_bytes(path, rounds(100), 0x2000, [](const Bytes& b) {
        audio::PatchState state(audio::SoundPatch::parse(b, "broken"));
        for (int i = 0; i < 4; ++i) state.tick(10.0f);
    });
    struct Program {
        const char* file = nullptr;
        const char* sound_class = nullptr;
        size_t nth = 0;
    };
    const Program others[] = {{"IG_GLOBAL/WIND_00_MB.abk", "FX_WIND"},
                              {"IG_GLOBAL/IMPACT_MB.abk", "IMPACT_WORLD"},
                              {"IG_GLOBAL/IMPACT_MB.abk", "IMPACT_SMOKABLE"},
                              {"SKIDS/SKID_PAV_MB.abk", "FX_SKID"},
                              {"SKIDS/SKIDS_DRIFT_MB.abk", "FX_SKID"},
                              {"IG_GLOBAL/SCRAPE_MB.abk", "SCRAPE_WORLD"},
                              {"TURBO/TURBO_00_MB.abk", "FX_TURBO_01"},
                              {"IG_GLOBAL/ROADNOISE_00_MB.abk", "FX_ROADNOISE", 0},
                              {"IG_GLOBAL/ROADNOISE_00_MB.abk", "FX_ROADNOISE", 1}};
    for (const Program& p : others) {
        read_changed_bytes(path_join(path_join(game_dir, "Sound"), p.file), rounds(100), 0x2000, [&](const Bytes& b) {
            audio::PatchState state(audio::SoundPatch::parse(b, "broken", p.sound_class, p.nth));
            for (int i = 0; i < 4; ++i) state.tick(10.0f);
        });
    }
    const TempFolder folder("nfsu_broken_files");
    read_changed_bytes(path, rounds(20), 0x8000, [&](const Bytes& b) {
        const std::string copy = folder.file("bank.abk");
        write_file(copy, b.data(), b.size());
        const audio::SoundBank bank = audio::SoundBank::load(copy);
        for (const audio::BankSample& s : bank.samples()) bank.decode(s);
    });
}

NFSU_TEST_DATA(broken_movies) {
    read_changed_bytes(path_join(game_dir, "Movies/THX_logo.mad"), rounds(10), 0x20000, [](const Bytes& b) {
        const media::EaMovie movie(b);
        media::MadDecoder decoder;
        for (size_t i = 0; i < (std::min)(movie.frame_count(), size_t(12)); ++i) decoder.decode(movie.video_chunk(i));
        movie.decode_audio();
    });
}
