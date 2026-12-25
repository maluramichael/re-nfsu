#include "scene/city.h"

#include "platform/os.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include "assets/chunk.h"
#include "assets/scenery.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "assets/track_data.h"
#include "core/file.h"
#include "core/hash.h"
#include "core/log.h"
#ifdef _WIN32
#include "gfx/shader.h"
#else
#include "gfx/native_render.h"
#endif
#include "gfx/texture_cache.h"
#include "gfx/world_shaders.h"
#include "physics/track_collision.h"

namespace nfsu {
namespace {

// Slot-Hashes, die der Sektionslader nicht als Weltmodell auflöst (0x44590b, 0x445917):
// der Himmel und seine Umgebungskarte für die Autospiegelung (string_hash geprüft).
constexpr uint32_t kSkydomeHash = 0xbe43edbb;        // "SKYDOME"
constexpr uint32_t kSkydomeEnvmapHash = 0x72923c81;  // "SKYDOME_ENVMAP"

// Effect_BindHeadlightTextures 0x40e740 / 0x40e900: Texture_FindByHash("HEADLIGHTS"), liegt in GLOBALB.
constexpr uint32_t kHeadlightsTextureHash = 0x28eefa9c;

#ifdef _WIN32
// RenderQueue_BindMaterial 0x40f43c: mov esi, 0xaa als ALPHAREF, wenn Texturrecord +0x55 == 1.
constexpr DWORD kWorldAlphaRef = 0xaa;
#endif

// Sektionen 2601..2699 sind Rennüberlagerungen je Strecke (Absperrungen, Startgrafik); 2600 gilt immer
// (BuildWantedSet 0x444b50 nimmt 2600 fest, die Strecke ergänzt ihre über 0x34154, für 1001 nur 2601).
bool is_race_overlay(int16_t id) {
    return id > 2600 && id < 2700;
}

ChunkFile load_first(const std::string& dir, std::initializer_list<const char*> names) {
    for (const char* n : names) {
        const std::string p = path_join(dir, n);
        if (file_exists(p)) return ChunkFile::load(p);
    }
    throw std::runtime_error("keine der Dateien gefunden in " + dir + ": " + *names.begin());
}

Vec3 row3(const Mat4& m, int r) {
    return {m.m[r][0], m.m[r][1], m.m[r][2]};
}

float box_distance(Vec3 p, Vec3 lo, Vec3 hi) {
    const float dx = std::max(std::max(lo.x - p.x, 0.0f), p.x - hi.x);
    const float dy = std::max(std::max(lo.y - p.y, 0.0f), p.y - hi.y);
    const float dz = std::max(std::max(lo.z - p.z, 0.0f), p.z - hi.z);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

// Starre Umkehrung (Drehung + Verschiebung, wie Matrix_InvertRigid 0x40bc10), für LocalEyePos.
Vec3 to_local(const Mat4& world, Vec3 p) {
    const Vec3 d = p - row3(world, 3);
    return {dot(d, row3(world, 0)) / std::max(1e-6f, dot(row3(world, 0), row3(world, 0))),
            dot(d, row3(world, 1)) / std::max(1e-6f, dot(row3(world, 1), row3(world, 1))),
            dot(d, row3(world, 2)) / std::max(1e-6f, dot(row3(world, 2), row3(world, 2)))};
}

WorldShaders::Program program_of(WorldEffect e) {
    switch (e) {
        case WorldEffect::Headlight:
            return WorldShaders::Headlight;
        case WorldEffect::Reflect:
            return WorldShaders::Reflect;
        case WorldEffect::HeadlightReflect:
            return WorldShaders::HeadlightReflect;
        case WorldEffect::Bone:
            return WorldShaders::Bone;
        default:
            return WorldShaders::World;  // Platz 5 (car.efx) kommt in der Stadt nicht vor
    }
}

#ifdef _WIN32
void set_sampler(GfxDevice* d, DWORD stage, D3DTEXTUREADDRESS address) {
    d->SetSamplerState(stage, D3DSAMP_ADDRESSU, address);
    d->SetSamplerState(stage, D3DSAMP_ADDRESSV, address);
    d->SetSamplerState(stage, D3DSAMP_MINFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(stage, D3DSAMP_MAGFILTER, D3DTEXF_LINEAR);
    d->SetSamplerState(stage, D3DSAMP_MIPFILTER, D3DTEXF_LINEAR);
}
#endif

struct FlareVertex {
    float x, y, z;
    uint32_t color;
    float u, v;
};

}  // namespace

// Was ein Bild über alle Durchgänge braucht.
struct City::FrameState {
    const TextureCache* textures = nullptr;
    WorldRenderOptions options;
    Mat4 view_projection;
    bool headlight = false;
    Mat4 headlight_vp;
    GfxTexture* headlight_texture = nullptr;
    GfxTexture* reflection = nullptr;
    float seconds = 0;
    Vec3 eye;
    FlareView flare_view;
};

City::City(GfxDevice* device, TextureCache& textures, const std::string& stream_path) {
    shaders_ = std::make_unique<WorldShaders>(device, headlight_ramp_texels());
    load_block(device, textures, ChunkFile::load(stream_path));
#ifndef _WIN32
    pack_.build(device);
#endif
    resolve_models();
    count_missing_textures(textures);
    build_group_cache(textures);
    log_line(
        "Stadt %s (ohne Strecke): %u Sektionen, %u Modelle (%u Formate offen), %u Platzierungen, "
        "%u Texturen fehlen",
        stream_path.c_str(), unsigned(sections_.size()), unsigned(models_.size()), unsigned(unsupported_),
        unsigned(placement_count_), unsigned(missing_textures_.size()));
}

City::City(GfxDevice* device, TextureCache& textures, const std::string& data_dir, int track_id) {
    shaders_ = std::make_unique<WorldShaders>(device, headlight_ramp_texels());
    const std::string tracks = path_join(data_dir, "Tracks");
    const std::string id = std::to_string(track_id);

    // Region aus der Streckentabelle: TRACKS\STREAM%s.BUN und TRACKS\STREAM%s_%d.BUN (0x4496a0).
    const ChunkFile globalb = load_first(path_join(data_dir, "Global"), {"GLOBALB.BUN", "GlobalB.lzc"});
    std::string region;
    for (const TrackInfo& t : load_track_infos(globalb))
        if (t.id == track_id) region = t.region;
    if (region.empty()) throw std::runtime_error("Strecke " + id + " steht nicht in GLOBALB (0x34201)");

    const ChunkFile trackb = ChunkFile::load(path_join(tracks, "TRACKB" + id + ".lzc"));
    stream_ = load_track_stream(trackb, track_id);
    has_track_ = true;

    // Texturen, die das Spiel während eines Rennens ohnehin geladen hat und auf die Stadtmodelle verweisen:
    // GLOBALB (GameFlow 0x448650; auch HEADLIGHTS und die Flare-Texturen HEADLIGHTGLOW usw.), INGAMEB (Rennen)
    // und TEX%dTRACK.BIN (0x44952b: Himmel SKY_OVERCASTA*, Streckenkarte).
    auto add_textures = [&](const ChunkFile& f) {
        textures.add_all(load_texture_packs(f));
        materials_.add_all(load_texture_materials(f));
    };
    add_textures(globalb);
    const std::string ingame = path_join(path_join(data_dir, "Global"), "INGAMEB.BUN");
    if (file_exists(ingame)) add_textures(ChunkFile::load(ingame));
    const std::string tex = path_join(tracks, "TEX" + id + "TRACK.BIN");
    if (file_exists(tex)) add_textures(ChunkFile::load(tex));

    const std::string files[3] = {"", path_join(tracks, "STREAM" + region + ".BUN"),
                                  path_join(tracks, "STREAM" + region + "_" + id + ".BUN")};
    size_t blocks = 0;
    for (const StreamRow& row : stream_.rows) {
        // Zeile 0 ("--", Dateiindex 0) beschreibt keinen Block der STREAM-Dateien.
        if (row.id <= 0 || row.size == 0 || row.file_index < 1 || row.file_index > 2) continue;
        if (!section_wanted(row.id)) continue;
        if (row.offset % 0x80 != 0)
            throw std::runtime_error(files[row.file_index] + ": Block " + row.name + " nicht auf 0x80 ausgerichtet");
        load_block(device, textures,
                   ChunkFile::from_bytes(read_file_range(files[row.file_index], row.offset, row.size), row.name));
        ++blocks;
    }
#ifndef _WIN32
    pack_.build(device);
#endif
    resolve_models();
    count_missing_textures(textures);
    build_group_cache(textures);
    load_lamps(trackb);
    log_line(
        "Stadt %s (Strecke %d, %s): %u Blöcke, %u Sektionen, %u Modelle (%u Formate offen), %u Platzierungen, "
        "%u Grenzpolygone, %u Texturen fehlen, Himmel %s, %u Lampen, %u Texturanimationen",
        region.c_str(), track_id, files[1].c_str(), unsigned(blocks), unsigned(sections_.size()),
        unsigned(models_.size()), unsigned(unsupported_), unsigned(placement_count_),
        unsigned(stream_.boundaries.size()), unsigned(missing_textures_.size()), sky_ ? "ja" : "nein",
        unsigned(lamp_count()), unsigned(animations_.size()));
}

City::~City() = default;

bool City::section_wanted(int16_t id) const {
    if (!is_race_overlay(id)) return true;
    return std::find(stream_.always.begin(), stream_.always.end(), id) != stream_.always.end();
}

void City::load_block(GfxDevice* device, TextureCache& textures, const ChunkFile& file) {
    textures.add_all(load_texture_packs(file));
    materials_.add_all(load_texture_materials(file));
    for (TextureAnimation& a : load_texture_animations(file)) animations_.push_back(std::move(a));

    for (const Solid& s : load_solids(file)) {
        if (models_.count(s.hash)) continue;
        if (!Model::supports(s)) {
            if (s.vertex_count) ++unsupported_;  // ohne Vertices: Platzhalter wie "__DELETEME"
            continue;
        }
#ifdef _WIN32
        auto model = std::make_unique<Model>(device, s);
#else
        auto model = std::make_unique<Model>(device, s, false);
        pack_.add(model.get(), s);
#endif
        models_.emplace(s.hash, std::move(model));
    }

    const std::vector<ScenerySection> sections = load_scenery_sections(file);
    const std::vector<std::vector<SlotLod>> lods = load_scenery_lods(file);
    if (lods.size() != sections.size()) throw std::runtime_error(file.name() + ": Slot-Schwellen passen nicht");
    for (size_t i = 0; i < sections.size(); ++i) {
        const ScenerySection& in = sections[i];
        if (!section_wanted(in.id)) continue;
        if (in.slots.size() != lods[i].size()) throw std::runtime_error(file.name() + ": Slotzahl passt nicht");
        Section sec;
        sec.id = in.id;
        for (size_t k = 0; k < in.slots.size(); ++k) {
            Slot slot;
            for (int l = 0; l < 6; ++l) slot.hashes[l] = in.slots[k].lod_hashes[l];
            slot.radius = in.slots[k].radius;
            slot.lod = lods[i][k];
            sec.slots.push_back(slot);
        }
        for (const ScenePlacement& p : in.placements) {
            if (p.slot >= in.slots.size()) throw std::runtime_error(file.name() + ": Platzierung ohne Slot");
            Placement out;
            out.slot = p.slot;
            out.flags = p.flags;
            out.position = row3(p.world, 3);
            // 0x445ec0: Flag 0x200 legt keine Matrix an, die Geometrie liegt schon in Weltkoordinaten.
            const bool world_space = (p.flags & placement_flag::WorldSpace) != 0;
            out.world = world_space ? Mat4::identity() : p.world;
            out.reflected = world_space ? Mat4::identity() : reflected_placement_matrix(p.world);
            out.lo = p.bounds_min;
            out.hi = p.bounds_max;
            const Slot& slot = sec.slots[p.slot];
            if (!sky_found_ && slot.hashes[0] == kSkydomeHash) {
                sky_world_ = out.world;
                sky_found_ = true;
            }
            sec.placements.push_back(out);
            ++placement_count_;
        }
        // Gleiche id zweimal kommt in STREAML1RA nicht vor (Test); wie 0x4457c0 gewinnt die letzte.
        if (!sections_.count(sec.id)) section_ids_.push_back(sec.id);
        sections_[sec.id] = std::move(sec);
    }
}

void City::resolve_models() {
    for (auto& [id, sec] : sections_) {
        for (Slot& slot : sec.slots) {
            for (int l = 0; l < 6; ++l) {
                const uint32_t h = slot.hashes[l];
                auto it = models_.find(h);
                slot.models[l] = (h && h != kSkydomeHash && h != kSkydomeEnvmapHash && it != models_.end())
                                     ? it->second.get()
                                     : nullptr;
            }
        }
    }
    auto sky = models_.find(kSkydomeHash);
    sky_ = (sky_found_ && sky != models_.end()) ? sky->second.get() : nullptr;
}

void City::count_missing_textures(const TextureCache& textures) {
    // Gruppen mit diesen Hashes zeichnet draw_items nicht (wie das Spiel, siehe kDefaultAlphaHash).
    missing_textures_.clear();
    std::unordered_map<uint32_t, bool> seen;
    for (const auto& [id, sec] : sections_) {
        for (const Slot& slot : sec.slots) {
            for (const Model* m : slot.models) {
                if (!m) continue;
                for (uint32_t t : m->texture_hashes())
                    if (seen.emplace(t, true).second && !textures.contains(t)) missing_textures_.push_back(t);
            }
        }
    }
    used_texture_count_ = seen.size();
}

void City::build_group_cache(const TextureCache& textures) {
    group_cache_.clear();
    group_cache_.reserve(models_.size());
    for (const auto& entry : models_) {
        const Model& model = *entry.second;
        CachedModel cached;
        cached.base_effect = mesh_effect(model.mesh_flags());
#ifndef _WIN32
        const WorldPack::ModelRange range = pack_.locate(&model);
        cached.bucket = uint8_t(range.bucket);
        cached.packed_index_base = range.index_base;
#endif
        for (const MeshGroup& g : model.groups()) {
            const uint32_t texture_hash = model.group_texture(g);
            const TextureMaterial* mat = materials_.find(texture_hash);
            cached.groups.push_back(CachedGroup{&g, mat, texture_hash, mat && mat->blend != TextureBlend::None,
                                                textures.drawable(texture_hash)});
        }
        group_cache_.emplace(&model, std::move(cached));
    }
}

void City::load_lamps(const ChunkFile& trackb) {
    // Gespiegelte Höhe je Lampe (0x5447c0 beim ersten Zeichnen über GroundQuery__FindSurfaceBelow 0x440a40).
    const TrackCollision collision = TrackCollision::load(trackb);
    for (const LampFlareSection& s : load_lamp_flares(trackb)) {
        LampSection out;
        out.id = s.id;
        out.lo = s.lo;
        out.hi = s.hi;
        for (const LampFlare& f : s.lamps) {
            if (!f.enabled) continue;  // 0x5447ff: +0xc == 0 zeichnet nichts
            Lamp l;
            l.input.position = f.position;
            l.input.direction = f.direction;
            // NOLINTNEXTLINE(bugprone-signed-char-misuse): der Typ ist vorzeichenbehaftet (+0x0d s8)
            l.input.type = f.type;
            l.input.flags = f.flags;
            SurfaceHit hit;
            if (collision.surface_below(f.position, hit))
                l.input.has_mirror = lamp_mirror_height(f.position.z, hit.height, l.input.mirror_z);
            out.lamps.push_back(l);
        }
        lamp_sections_.push_back(std::move(out));
    }
}

size_t City::lamp_count() const {
    size_t n = 0;
    for (const LampSection& s : lamp_sections_) n += s.lamps.size();
    return n;
}

GfxTexture* City::reflection_texture() const {
    return shaders_ ? shaders_->reflection_texture() : nullptr;
}

void City::release_device_resources() {
    if (shaders_) shaders_->release_default_pool();
    reflection_valid_ = false;
    reflection_frame_ = 0;
}

void City::update_texture_animation(float seconds) {
    // TexAnim::Update 0x545ea0: Eintrag i bekommt die D3D-Textur von Eintrag (i + Bild) % n. Hier als Umleitung
    // der Hashes, die TextureCache bleibt unverändert.
    texture_remap_.clear();
    for (const TextureAnimation& a : animations_) {
        const int n = int(a.frames.size());
        if (n == 0) continue;
        const int cur = texture_anim_frame(a.frames_per_second, n, seconds);
        for (int i = 0; i < n; ++i) texture_remap_[a.frames[size_t(i)]] = a.frames[size_t((i + cur) % n)];
    }
}

void City::collect(const CityView& view, const std::vector<int16_t>& ids, uint32_t flags, bool reflected,
                   const Frustum& frustum, const Frustum* headlight, float focal, std::vector<DrawItem>& out,
                   size_t* culled_mask, size_t* culled_lod, size_t* culled_frustum) const {
    for (int16_t id : ids) {
        auto it = sections_.find(id);
        if (it == sections_.end()) continue;
        const Section& sec = it->second;
        for (const Placement& p : sec.placements) {
            if (!placement_visible(flags, p.flags)) {
                if (culled_mask) ++*culled_mask;
                continue;
            }
            const Slot& slot = sec.slots[p.slot];
            const int size = projected_size(view.eye, view.forward, p.position, slot.radius, focal);
            bool present[6];
            for (int l = 0; l < 6; ++l) present[l] = slot.models[l] != nullptr;
            const int lod = choose_lod_for_view(flags, slot.lod.min_size, present, size);
            if (lod < 0) {
                if (culled_lod) ++*culled_lod;
                continue;
            }
            if (!frustum.intersects(p.lo, p.hi) ||
                (view.max_distance > 0 && box_distance(view.eye, p.lo, p.hi) > view.max_distance)) {
                if (culled_frustum) ++*culled_frustum;
                continue;
            }
            // Flag 0x200 (0x409090 über 0x4468a0): Platzierung steht auch in der Liste der Scheinwerferansicht.
            // Hier: Quader schneidet den Scheinwerferkegel (die Ansicht 8 wählt ihre Liste genauso über
            // Sichtpyramide und Stufe; vermutet gleichwertig).
            const bool lit = headlight && headlight->intersects(p.lo, p.hi);
            out.push_back({slot.models[lod], reflected ? &p.reflected : &p.world, lit});
        }
    }
}

#ifdef _WIN32
void City::draw_items(GfxDevice* device, const FrameState& f, const std::vector<DrawItem>& items, WorldPass pass,
                      bool reflection_pass) {
#else
void City::draw_items(GfxDevice* device, const FrameState& f, const std::vector<DrawItem>& items, WorldPass pass,
                      bool reflection_pass, bool depth_test, bool depth_write) {
#endif
    commands_.clear();
    for (const DrawItem& d : items) {
        const Model& m = *d.model;
        const auto cache_it = group_cache_.find(&m);
        if (cache_it == group_cache_.end()) continue;
        const CachedModel& cached = cache_it->second;
        const WorldEffect effect = remap_effect(cached.base_effect, d.in_headlight && f.headlight, f.options);
        const WorldShaders::Program prog = program_of(effect);
        for (const CachedGroup& cg : cached.groups) {
            if (cg.blended != (pass == WorldPass::Blended)) continue;
            // Unbekannte Textur oder DEFAULTALPHA: nicht zeichnen. Geprüft wird der Hash des Solids, nicht das Bild
            // der Texturanimation (das Spiel prüft den Eintrag beim Einreihen).
            if (!cg.drawable) {
                ++stats_.groups_without_texture;
                continue;
            }
            DrawCommand command;
            command.model = &m;
            command.world = d.world;
            command.group = cg.group;
            command.material = cg.material;
            command.texture_hash = cg.texture_hash;
            command.effect = effect;
            command.program = uint8_t(prog);
            command.sequence = uint32_t(commands_.size());
#ifndef _WIN32
            command.bucket = cached.bucket;
            command.packed_index_base = cached.packed_index_base;
#endif
            commands_.push_back(command);
        }
    }

    // Undurchsichtige Flächen dürfen umsortiert werden; nach Programm, Effekt, Modell, Textur und Welt gruppiert
    // sinken Programm-, Puffer- und Texturwechsel. Unter macOS/Linux kommt der Stride-Bucket vor dem Modell dazu,
    // weil die gepackten Puffer nur beim Bucket-Wechsel gebunden werden. Gemischte Flächen behalten ihre
    // Reihenfolge.
    if (pass == WorldPass::Opaque) {
#ifdef _WIN32
        std::stable_sort(commands_.begin(), commands_.end(), [](const DrawCommand& a, const DrawCommand& b) {
            if (a.program != b.program) return a.program < b.program;
            if (a.effect != b.effect) return uint8_t(a.effect) < uint8_t(b.effect);
            if (a.model != b.model) return std::less<const Model*>()(a.model, b.model);
            if (a.texture_hash != b.texture_hash) return a.texture_hash < b.texture_hash;
            if (a.world != b.world) return std::less<const Mat4*>()(a.world, b.world);
            return false;
        });
#else
        // std::sort avoids stable_sort's temporary allocation; the sequence tie-breaker keeps the
        // original order for equal keys, so groups of one placement stay adjacent and share uploads.
        std::sort(commands_.begin(), commands_.end(), [](const DrawCommand& a, const DrawCommand& b) {
            if (a.program != b.program) return a.program < b.program;
            if (a.effect != b.effect) return uint8_t(a.effect) < uint8_t(b.effect);
            if (a.bucket != b.bucket) return a.bucket < b.bucket;
            if (a.model != b.model) return std::less<const Model*>()(a.model, b.model);
            if (a.texture_hash != b.texture_hash) return a.texture_hash < b.texture_hash;
            if (a.world != b.world) return std::less<const Mat4*>()(a.world, b.world);
            return a.sequence < b.sequence;
        });
#endif
    }

#ifdef _WIN32
    int program = -1;
    const Mat4* bound_world = nullptr;
    const Model* bound_model = nullptr;
    GfxTexture* bound_texture = nullptr;
    bool texture_valid = false;
    bool alpha_ref_set = false;
    int alpha_test = -1;
    int blend_mode = -1;
    UvOffset bound_uv;
    bool uv_valid = false;
    for (const DrawCommand& c : commands_) {
        const Model& m = *c.model;
        const WorldShaders::Program prog = static_cast<WorldShaders::Program>(c.program);
        if (int(prog) != program) {
            shaders_->bind(device, prog);
            program = int(prog);
            bound_world = nullptr;
            uv_valid = false;
            // Sampler wie die sampler_state-Blöcke der .efx.
            set_sampler(device, 0, D3DTADDRESS_WRAP);
            if (prog == WorldShaders::Reflect) {
                device->SetTexture(1, reflection_pass ? nullptr : f.reflection);
                set_sampler(device, 1, D3DTADDRESS_WRAP);
            } else if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect) {
                device->SetTexture(1, f.headlight_texture);
                set_sampler(device, 1, D3DTADDRESS_CLAMP);
                device->SetTexture(2, shaders_->headlight_ramp());
                set_sampler(device, 2, D3DTADDRESS_CLAMP);
                if (prog == WorldShaders::HeadlightReflect) {
                    device->SetTexture(3, reflection_pass ? nullptr : f.reflection);
                    set_sampler(device, 3, D3DTADDRESS_WRAP);
                }
                set_ps_vector(device, 0, kHeadlightColor[0], kHeadlightColor[1], kHeadlightColor[2],
                              kHeadlightColor[3]);
            } else if (prog == WorldShaders::Bone) {
                // Ruhehaltung: alle Knochen Einheitsmatrix. Diese Konstanten sind für alle Bone-Objekte gleich
                // und werden erst beim nächsten Programmwechsel überschrieben.
                set_vs_vector(device, 5, 0.5f, 0.5f, 0.5f, 0.5f);
                for (UINT r = 6; r < 15; ++r) set_vs_vector(device, r, 0, 0, 0, 0);
                set_vs_vector(device, 15, 1, 1, 1, 0.5f);
                set_vs_vector(device, 16, 0, 0, 0, 0);
                for (UINT b = 0; b < 16; ++b) set_vs_matrix(device, 17 + b * 4, Mat4::identity());
            }
        }
        if (&m != bound_model) {
            m.bind_buffers(device);
            device->SetVertexDeclaration(m.skinned()                              ? shaders_->bone_declaration()
                                         : m.vertex_stride() == solid_stride::Car ? shaders_->lit_declaration()
                                                                                  : shaders_->world_declaration());
            bound_model = &m;
        }
        if (c.world != bound_world) {
            set_vs_matrix(device, 0, *c.world * f.view_projection);  // 0x410400: Welt * Ansicht +0x80
            if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect)
                set_vs_matrix(device, 5, headlight_texture_matrix(*c.world, f.headlight_vp));
            if (prog == WorldShaders::Bone) {
                // HarmonicCoeff, DiffuseMin und DiffuseRange setzt im Spiel CarRender_LitBodyPathA (0x446730)
                // aus Lichtern der Strecke; hier Annahme: gleichmäßiges Grau 0.5, damit Licht * Textur * 2
                // die Textur ergibt.
                const Vec3 le = to_local(*c.world, f.eye);
                set_vs_vector(device, 4, le.x, le.y, le.z, 1);
            }
            bound_world = c.world;
        }
        // RenderQueue_BindMaterial 0x40f3d0: Alphatest, Mischen, Tiefe schreiben, UV-Verschiebung.
        if (!alpha_ref_set) {
            device->SetRenderState(D3DRS_ALPHAREF, kWorldAlphaRef);
            alpha_ref_set = true;
        }
        const bool want_alpha = c.material && c.material->alpha_test;
        if (alpha_test != int(want_alpha)) {
            device->SetRenderState(D3DRS_ALPHATESTENABLE, want_alpha ? TRUE : FALSE);
            alpha_test = int(want_alpha);
        }
        if (pass == WorldPass::Blended) {
            const int mode = c.material && c.material->blend == TextureBlend::Additive ? 2 : 1;
            if (blend_mode != mode) {
                device->SetRenderState(D3DRS_ALPHABLENDENABLE, TRUE);
                device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
                device->SetRenderState(D3DRS_DESTBLEND, mode == 2 ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
                blend_mode = mode;
            }
        }
        if (prog == WorldShaders::World || prog == WorldShaders::Headlight) {
            // Nur Plätze 0 und 1 haben TextureOffset (0x40f590: cmp [effect], 0 / 1).
            UvOffset o;
            if (c.material && f.options.texture_animation) o = texture_scroll(*c.material, f.seconds);
            if (!uv_valid || o.u != bound_uv.u || o.v != bound_uv.v) {
                set_vs_vector(device, 4, o.u, o.v, 0, 0);
                bound_uv = o;
                uv_valid = true;
            }
        }
        auto remap = texture_remap_.find(c.texture_hash);
        GfxTexture* tex = f.textures->find(remap != texture_remap_.end() ? remap->second : c.texture_hash);
        if (!texture_valid || tex != bound_texture) {
            device->SetTexture(0, tex);
            bound_texture = tex;
            texture_valid = true;
        }
        m.draw_group(device, *c.group);
        ++stats_.groups_by_effect[size_t(c.effect)];
    }
#else
    struct NativeBatch {
        render::Pipeline* pipeline = nullptr;
        uint32_t arena_offset = 0;
        uint32_t block_size = 0;
        GfxTexture* texture = nullptr;
        uint32_t index_count = 0;
        uint32_t first_index = 0;
        uint32_t instance_count = 0;
        WorldShaders::Program program = WorldShaders::World;
        uint8_t bucket = 0xff;
    };
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    const render::SamplerDesc clamp = gfx::clamp_sampler(render::Filter::Linear, render::MipFilter::Linear);
    shaders_->arena_reset();
    std::vector<NativeBatch> batches;
    batches.reserve(commands_.size());
    for (size_t i = 0; i < commands_.size();) {
        const DrawCommand& first = commands_[i];
        const Model& m = *first.model;
        const WorldShaders::Program prog = static_cast<WorldShaders::Program>(first.program);
        const bool blended = pass == WorldPass::Blended;
        const bool additive = blended && first.material && first.material->blend == TextureBlend::Additive;
        const bool alpha_test = first.material && first.material->alpha_test;
        render::Pipeline* pipe = shaders_->pipeline(prog, m.vertex_stride(), depth_test, blended ? false : depth_write,
                                                    blended, additive, alpha_test);
        UvOffset o;
        if ((prog == WorldShaders::World || prog == WorldShaders::Headlight) && first.material &&
            f.options.texture_animation)
            o = texture_scroll(*first.material, f.seconds);
        auto remap = texture_remap_.find(first.texture_hash);
        GfxTexture* tex = f.textures->find(remap != texture_remap_.end() ? remap->second : first.texture_hash);
        const uint32_t first_index = first.packed_index_base + first.group->start_index;

        // Commands are sorted by program, effect, bucket, model, texture and world, so one model/group
        // with the same material forms a contiguous run of placements that share one instanced draw.
        size_t end = i + 1;
        for (; end < commands_.size() && end - i < WorldShaders::kInstanceChunk; ++end) {
            const DrawCommand& c = commands_[end];
            if (c.program != first.program || c.effect != first.effect || c.bucket != first.bucket ||
                c.model != first.model || c.group != first.group || c.material != first.material ||
                c.texture_hash != first.texture_hash || c.packed_index_base != first.packed_index_base)
                break;
        }

        const uint32_t batch_count = uint32_t(end - i);
        Mat4 clips[WorldShaders::kInstanceChunk] = {};
        Mat4 lamp_clips[WorldShaders::kInstanceChunk] = {};
        Vec3 local_eyes[WorldShaders::kInstanceChunk] = {};
        for (size_t k = i; k < end; ++k) {
            const DrawCommand& c = commands_[k];
            clips[k - i] = *c.world * f.view_projection;
            if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect)
                lamp_clips[k - i] = headlight_texture_matrix(*c.world, f.headlight_vp);
            else if (prog == WorldShaders::Bone)
                local_eyes[k - i] = to_local(*c.world, f.eye);
            ++stats_.groups_by_effect[size_t(c.effect)];
        }

        NativeBatch batch;
        batch.pipeline = pipe;
        batch.texture = tex;
        batch.index_count = first.group->index_count;
        batch.first_index = first_index;
        batch.instance_count = batch_count;
        batch.program = prog;
        batch.bucket = first.bucket;
        if (prog == WorldShaders::Headlight || prog == WorldShaders::HeadlightReflect)
            batch.arena_offset = shaders_->arena_add_headlight(prog, clips, lamp_clips, batch_count, o.u, o.v);
        else if (prog == WorldShaders::Bone)
            batch.arena_offset = shaders_->arena_add_bone(prog, clips, local_eyes, batch_count);
        else
            batch.arena_offset = shaders_->arena_add_world(prog, clips, batch_count, o.u, o.v);
        batch.block_size = shaders_->arena_block_size(prog);
        batches.push_back(batch);
        i = end;
    }
    for (int p = 0; p < WorldShaders::ProgramCount; ++p) {
        const auto prog = static_cast<WorldShaders::Program>(p);
        if (shaders_->arena_used(prog) == 0) continue;
        shaders_->arena_upload(prog);
    }

    int program = -1;
    int bound_bucket = -1;
    GfxTexture* bound_texture = nullptr;
    bool texture_valid = false;
    render::Pipeline* bound_pipeline = nullptr;
    for (const NativeBatch& batch : batches) {
        if (batch.pipeline != bound_pipeline) {
            device->bind_pipeline(batch.pipeline);
            bound_pipeline = batch.pipeline;
        }
        if (int(batch.program) != program) {
            program = int(batch.program);
            if (batch.program == WorldShaders::Reflect) {
                device->set_texture(1, reflection_pass ? nullptr : f.reflection, wrap);
            } else if (batch.program == WorldShaders::Headlight || batch.program == WorldShaders::HeadlightReflect) {
                device->set_texture(1, f.headlight_texture, clamp);
                device->set_texture(2, shaders_->headlight_ramp(), clamp);
                if (batch.program == WorldShaders::HeadlightReflect)
                    device->set_texture(3, reflection_pass ? nullptr : f.reflection, wrap);
            }
        }
        device->bind_uniform_range(0, shaders_->arena_buffer(batch.program), batch.arena_offset, batch.block_size);
        if (int(batch.bucket) != bound_bucket) {
            pack_.bind(device, int(batch.bucket));
            bound_bucket = int(batch.bucket);
        }
        if (!texture_valid || batch.texture != bound_texture) {
            device->set_texture(0, batch.texture, wrap);
            bound_texture = batch.texture;
            texture_valid = true;
        }
        device->draw_indexed(render::PrimitiveTopology::TriangleList, batch.index_count, batch.first_index, 0,
                             batch.instance_count);
    }
#endif
}

void City::draw_sky(GfxDevice* device, const FrameState& f, const CityView& view) {
    // Kuppel mit 6.256 m Radius um (-692, 2132, 0): eigene ferne Projektion, ohne Tiefe, vor allem anderen.
    Mat4 proj = view.projection;
    const float zn = 1.0f, zf = 20000.0f;
    proj.m[2][2] = zf / (zf - zn);
    proj.m[3][2] = -zn * zf / (zf - zn);
    FrameState sky = f;
    sky.view_projection = view.view * proj;
    sky.headlight = false;
    const std::vector<DrawItem> items = {{sky_, &sky_world_, false}};
#ifdef _WIN32
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    draw_items(device, sky, items, WorldPass::Opaque, false);
    draw_items(device, sky, items, WorldPass::Blended, false);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
#else
    draw_items(device, sky, items, WorldPass::Opaque, false, false, false);
    draw_items(device, sky, items, WorldPass::Blended, false, false, false);
#endif
}

size_t City::draw_lamp_flares(GfxDevice* device, const FrameState& f, int boundary, int mode) {
    // LampFlares_Draw 0x544f30: Grenzpolygon der Kamera, dessen Sichtliste; je Sektion mit id % 100 < 10 einmal
    // (0x544e90, Merker +0 der Tabelle 0x740b50), Quader der Sektion gegen die Sichtpyramide, dann jeder Record.
    // Außerhalb aller Polygone zeichnet das Spiel keine Lampen (iVar2 == 0).
    if (boundary < 0 || lamp_sections_.empty() || !f.options.light_glow) return 0;
    const Frustum frustum(f.view_projection);
    std::vector<FlareVertex> verts;
    std::vector<uint32_t> textures;
    std::vector<int16_t> done;
    for (int16_t id : stream_.boundaries[size_t(boundary)].sections) {
        if (id < 0 || id % 100 > 9) continue;
        if (std::find(done.begin(), done.end(), id) != done.end()) continue;
        done.push_back(id);
        auto it = std::find_if(lamp_sections_.begin(), lamp_sections_.end(),
                               [&](const LampSection& s) { return s.id == id; });
        if (it == lamp_sections_.end() || !frustum.intersects(it->lo, it->hi)) continue;
        for (const Lamp& l : it->lamps) {
            FlareQuad q[2];
            const int n = lamp_flare_quads(l.input, f.flare_view, mode, 1.0f, q);  // Stärke 1.0 (0x544f30)
            for (int k = 0; k < n; ++k) {
                for (int c = 0; c < 4; ++c)
                    verts.push_back({q[k].corner[c].x, q[k].corner[c].y, q[k].corner[c].z, q[k].argb, q[k].uv[c][0],
                                     q[k].uv[c][1]});
                textures.push_back(q[k].texture_hash);
            }
        }
    }
    if (textures.empty()) return 0;
    // 0x5443f0 -> 0x40c300: world.efx (der Effekt ist vorher gewählt), Einheitsmatrix, Material der Flare-Textur
    // (HEADLIGHTGLOW: +0x56 = 2 additiv, +0x55 = 2 ohne Alphatest), Fächer aus 2 Dreiecken.
#ifdef _WIN32
    shaders_->bind(device, WorldShaders::World);
    device->SetVertexDeclaration(shaders_->world_declaration());
    set_sampler(device, 0, D3DTADDRESS_WRAP);
    set_vs_matrix(device, 0, f.view_projection);
    set_vs_vector(device, 4, 0, 0, 0, 0);
    // Aufeinanderfolgende Flares mit derselben Textur als eine Dreiecksliste: gleiche Dreiecke in gleicher
    // Reihenfolge, ein Zeichenaufruf statt einem je Flare.
    std::vector<FlareVertex> batch;
    batch.reserve(verts.size() / 2);
    for (size_t k = 0; k < textures.size();) {
        const uint32_t texture = textures[k];
        batch.clear();
        while (k < textures.size() && textures[k] == texture) {
            const FlareVertex* v = &verts[k * 4];
            batch.insert(batch.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
            ++k;
        }
        const TextureMaterial* mat = materials_.find(texture);
        const TextureBlend blend = mat ? mat->blend : TextureBlend::Additive;
        device->SetRenderState(D3DRS_ALPHATESTENABLE, mat && mat->alpha_test ? TRUE : FALSE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, blend != TextureBlend::None ? TRUE : FALSE);
        device->SetRenderState(D3DRS_SRCBLEND, D3DBLEND_SRCALPHA);
        device->SetRenderState(D3DRS_DESTBLEND, blend == TextureBlend::Additive ? D3DBLEND_ONE : D3DBLEND_INVSRCALPHA);
        device->SetTexture(0, f.textures->find(texture));
        device->DrawPrimitiveUP(D3DPT_TRIANGLELIST, UINT(batch.size() / 3), batch.data(), sizeof(FlareVertex));
    }
#else
    const Mat4 flare_clip = f.view_projection;
    shaders_->upload_world_batch(&flare_clip, 1, 0, 0);
    render::Buffer* params = shaders_->params(WorldShaders::World);
    const render::SamplerDesc wrap = gfx::wrap_sampler(render::Filter::Linear, render::MipFilter::Linear);
    std::vector<FlareVertex> batch;
    batch.reserve(verts.size() / 2);
    for (size_t k = 0; k < textures.size();) {
        const uint32_t texture = textures[k];
        batch.clear();
        while (k < textures.size() && textures[k] == texture) {
            const FlareVertex* v = &verts[k * 4];
            batch.insert(batch.end(), {v[0], v[1], v[2], v[0], v[2], v[3]});
            ++k;
        }
        const TextureMaterial* mat = materials_.find(texture);
        const TextureBlend blend = mat ? mat->blend : TextureBlend::Additive;
        const bool blend_on = blend != TextureBlend::None;
        const bool additive = blend == TextureBlend::Additive;
        const bool alpha_test = mat && mat->alpha_test;
        render::Pipeline* pipe =
            shaders_->pipeline(WorldShaders::World, solid_stride::World, true, false, blend_on, additive, alpha_test);
        device->bind_pipeline(pipe);
        device->set_constant_buffer(0, params);
        device->set_texture(0, f.textures->find(texture), wrap);
        device->draw_immediate(render::PrimitiveTopology::TriangleList, uint32_t(batch.size()), batch.data(),
                               sizeof(FlareVertex));
    }
#endif
    return textures.size();
}

#ifdef _WIN32
void City::restore_fixed_pipeline(GfxDevice* device) {
    unbind_shaders(device);
    for (DWORD s = 1; s < 4; ++s) {
        device->SetTexture(s, nullptr);
        device->SetSamplerState(s, D3DSAMP_ADDRESSU, D3DTADDRESS_WRAP);
        device->SetSamplerState(s, D3DSAMP_ADDRESSV, D3DTADDRESS_WRAP);
    }
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHAREF, 0x40);
    device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
}
#endif

void City::draw(GfxDevice* device, const TextureCache& textures, const CityView& view) {
    stats_ = CityDrawStats{};
#ifdef _WIN32
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view.view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&view.projection));
#else
    const render::StateSnapshot saved = device->save_state();
#endif

    FrameState f;
    f.textures = &textures;
    f.options = view.options;
    f.view_projection = view.view * view.projection;
    f.eye = view.eye;
    f.seconds = view.time;
    f.flare_view.eye = view.eye;
    f.flare_view.right = {view.view.m[0][0], view.view.m[1][0], view.view.m[2][0]};
    f.flare_view.up = {view.view.m[0][1], view.view.m[1][1], view.view.m[2][1]};
    f.flare_view.forward = {view.view.m[0][2], view.view.m[1][2], view.view.m[2][2]};
    f.flare_view.view_projection = f.view_projection;
    const float focal = view.projection.m[0][0] * view.viewport_width * 0.5f;  // 0x40dcb0
    f.flare_view.focal = focal;
    if (view.options.texture_animation)
        update_texture_animation(f.seconds);
    else
        texture_remap_.clear();

    // Scheinwerfer (Ansicht 8): nur mit Auto und Option HEADLIGHTS.
    HeadlightProjector projector;
    std::unique_ptr<Frustum> headlight_frustum;
    if (view.headlight_car && view.options.headlights) {
        projector = headlight_projector(*view.headlight_car);
        f.headlight = true;
        f.headlight_vp = projector.view_projection;
        f.headlight_texture = textures.find(kHeadlightsTextureHash);
        // Der Kegel liegt in [-0.5, 0.5] der Scheinwerferprojektion (S verschiebt um 0.5, CLAMP schneidet ab);
        // für die Auswahl genügt die volle Pyramide.
        headlight_frustum = std::make_unique<Frustum>(projector.view_projection);
    }

    // Sektionswahl (0x446400). Ohne Streckendaten: alles Geladene.
    std::vector<int16_t> ids;
    int b = -1;
    if (has_track_) {
        if (last_boundary_ >= 0 && stream_.boundaries[size_t(last_boundary_)].contains(view.eye.x, view.eye.y))
            b = last_boundary_;
        else
            b = stream_.find_boundary(view.eye.x, view.eye.y);
        if (b >= 0) last_boundary_ = b;
        stats_.boundary_id = b >= 0 ? stream_.boundaries[size_t(b)].id : -1;
        ids = select_sections(stream_, b, section_ids_, [&](int16_t id) { return sections_.count(id) != 0; });
    } else {
        ids = section_ids_;
    }
    stats_.sections = ids.size();

    const Frustum frustum(f.view_projection);
    items_.clear();
    collect(view, ids, view.flags, false, frustum, headlight_frustum.get(), focal, items_, &stats_.culled_mask,
            &stats_.culled_lod, &stats_.culled_frustum);
    stats_.placements = items_.size();
    for (const DrawItem& d : items_) stats_.headlight_placements += d.in_headlight ? 1 : 0;

#ifdef _WIN32
    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);

    // 1. Straßenspiegelung (0x409580 Anfang): Ziel 320 x 240 wählen und schwarz löschen (SceneRTSelect 0x40abd0:
    //    Clear(0, 0, 7, 0xff000000, 1.0, 0)). Bei ROADREFLECTION >= 2 Welt und Autos, dann Lampen-Flares (Modus 2).
    if (view.options.road_reflection && has_track_ && shaders_->ensure_reflection_target(device)) {
        ComPtr<IDirect3DSurface9> old_target, old_depth;
        device->GetRenderTarget(0, old_target.put());
        device->GetDepthStencilSurface(old_depth.put());
        D3DVIEWPORT9 old_vp = {};
        device->GetViewport(&old_vp);
        device->SetRenderTarget(0, shaders_->reflection_surface());
        device->SetDepthStencilSurface(shaders_->reflection_depth());
        const D3DVIEWPORT9 vp = {0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight, 0.0f, 1.0f};
        device->SetViewport(&vp);
        device->Clear(0, nullptr, D3DCLEAR_TARGET | D3DCLEAR_ZBUFFER | D3DCLEAR_STENCIL, 0xff000000, 1.0f, 0);

        FrameState rf = f;
        rf.headlight = false;  // Flag 0x200 gilt nur beim Einreihen der Spieleransicht
        if (view.options.road_reflection > 1) {
            reflected_items_.clear();
            collect(view, ids, reflection_view_flags((view.flags & 0x04) != 0), true, frustum, nullptr, focal,
                    reflected_items_, nullptr, nullptr, nullptr);
            stats_.reflected_placements = reflected_items_.size();
            device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
            draw_items(device, rf, reflected_items_, WorldPass::Opaque, true);
            device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
            draw_items(device, rf, reflected_items_, WorldPass::Blended, true);
            device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
            device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
            if (view.draw_reflected_cars) {
                restore_fixed_pipeline(device);
                view.draw_reflected_cars(device);
            }
        }
        device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
        stats_.reflected_flares = draw_lamp_flares(device, rf, b, 2);
        device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
        device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);

        device->SetRenderTarget(0, old_target.get());
        device->SetDepthStencilSurface(old_depth.get());
        device->SetViewport(&old_vp);
        f.reflection = shaders_->reflection_texture();
    }

    // 2. Spieleransicht: Himmel, Welt (undurchsichtig, dann gemischt ohne Tiefe schreiben), Lampen-Flares ohne
    //    Tiefe schreiben (0x409a55.., ZWRITE 0 um LampFlares_Draw).
    if (view.sky && sky_ && has_track_) {
        draw_sky(device, f, view);
        stats_.sky = true;
    }
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    draw_items(device, f, items_, WorldPass::Opaque, false);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    draw_items(device, f, items_, WorldPass::Blended, false);
    // 0x409580: nach der Welt die Autos (DrawRaceCarList, DrawShowcaseCarList), dann Emitter und Partikel, zuletzt
    // die Flares. Zeichnet der Aufrufer die Autos erst nach draw, verdecken sie Flares davor.
    if (view.draw_cars) {
        restore_fixed_pipeline(device);
        view.draw_cars(device);
        device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
        device->SetRenderState(D3DRS_ALPHAFUNC, D3DCMP_GREATEREQUAL);
    }
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    const std::function<void()> lamps = [&] { stats_.flares = draw_lamp_flares(device, f, b, 0); };
    if (view.flare_layer)
        view.flare_layer(lamps);
    else
        lamps();

    // Zustand für nachfolgende Zeichner (Auto) zurücksetzen.
    restore_fixed_pipeline(device);
    if (!keep_device_resources_) shaders_->release_default_pool();
#else
    // 1. Straßenspiegelung (0x409580 Anfang): Ziel 320 x 240 wählen und schwarz löschen. The native
    //    backend updates it every other frame and reuses the previous reflection image in between.
    if (!view.options.road_reflection || !has_track_) {
        reflection_valid_ = false;
    } else if (shaders_->ensure_reflection_target(device)) {
        const bool update = !reflection_valid_ || (reflection_frame_++ & 1u) == 0;
        if (update) {
            const render::Viewport reflection_vp{0, 0, WorldShaders::kReflectionWidth, WorldShaders::kReflectionHeight};
            device->set_render_target(shaders_->reflection_target());
            device->set_viewport(reflection_vp);
            device->clear(true, true, true, 0xff000000, 1.0, 0);

            FrameState rf = f;
            rf.headlight = false;  // Flag 0x200 gilt nur beim Einreihen der Spieleransicht
            if (view.options.road_reflection > 1) {
                reflected_items_.clear();
                collect(view, ids, reflection_view_flags((view.flags & 0x04) != 0), true, frustum, nullptr, focal,
                        reflected_items_, nullptr, nullptr, nullptr);
                stats_.reflected_placements = reflected_items_.size();
                draw_items(device, rf, reflected_items_, WorldPass::Opaque, true);
                draw_items(device, rf, reflected_items_, WorldPass::Blended, true);
                if (view.draw_reflected_cars) {
                    view.draw_reflected_cars(device);
                    device->set_render_target(shaders_->reflection_target());
                    device->set_viewport(reflection_vp);
                }
            }
            stats_.reflected_flares = draw_lamp_flares(device, rf, b, 2);
            device->set_render_target(saved.target);
            device->set_viewport(saved.viewport);
            reflection_valid_ = true;
        }
        f.reflection = shaders_->reflection_texture();
    }

    // 2. Spieleransicht: Himmel, Welt (undurchsichtig, dann gemischt ohne Tiefe schreiben), Lampen-Flares ohne
    //    Tiefe schreiben.
    if (view.sky && sky_ && has_track_) {
        draw_sky(device, f, view);
        stats_.sky = true;
    }
    draw_items(device, f, items_, WorldPass::Opaque, false);
    draw_items(device, f, items_, WorldPass::Blended, false);
    if (view.draw_cars) {
        view.draw_cars(device);
        device->set_render_target(saved.target);
        device->set_viewport(saved.viewport);
    }
    const std::function<void()> lamps = [&] { stats_.flares = draw_lamp_flares(device, f, b, 0); };
    if (view.flare_layer)
        view.flare_layer(lamps);
    else
        lamps();
    device->restore_state(saved);
    if (!keep_device_resources_) {
        shaders_->release_default_pool();
        reflection_valid_ = false;
    }
#endif
}

#ifdef _WIN32
void City::draw(GfxDevice* device, const TextureCache& textures, Vec3 eye, float max_distance) {
    CityView v;
    device->GetTransform(D3DTS_VIEW, reinterpret_cast<D3DMATRIX*>(&v.view));
    device->GetTransform(D3DTS_PROJECTION, reinterpret_cast<D3DMATRIX*>(&v.projection));
    D3DVIEWPORT9 vp = {};
    device->GetViewport(&vp);
    v.viewport_width = float(vp.Width);
    v.eye = eye;
    // Mat4::look_at legt die Blickachse in die dritte Spalte.
    v.forward = normalize({v.view.m[0][2], v.view.m[1][2], v.view.m[2][2]});
    v.flags = player_view_flags(false);
    v.max_distance = max_distance;
    draw(device, textures, v);
}
#endif

float City::height_near(Vec3 p) const {
    // Straßenstücke (Flag 0x200) haben Quader in Weltkoordinaten. Unter allen flachen (unter 25 m hoch),
    // die p enthalten, liefert das niedrigste die Oberkante (Brücken und Dächer liegen darüber).
    float road_z = 1e30f;
    float best_d = 1e30f, near_z = 0;
    for (const auto& [id, sec] : sections_) {
        for (const Placement& pl : sec.placements) {
            if ((pl.flags & placement_flag::WorldSpace) && p.x >= pl.lo.x && p.x <= pl.hi.x && p.y >= pl.lo.y &&
                p.y <= pl.hi.y && pl.hi.z - pl.lo.z < 25.0f)
                road_z = std::min(road_z, pl.hi.z);
            const float dx = pl.position.x - p.x, dy = pl.position.y - p.y;
            const float d = dx * dx + dy * dy;
            if (!(pl.flags & placement_flag::WorldSpace) && d < best_d) {
                best_d = d;
                near_z = pl.position.z;
            }
        }
    }
    return road_z < 1e29f ? road_z : near_z;
}

}  // namespace nfsu
