#include "scene/city.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <stdexcept>

#include "assets/chunk.h"
#include "assets/scenery.h"
#include "assets/solid.h"
#include "assets/texture_material.h"
#include "assets/texture_pack.h"
#include "assets/track_data.h"
#include "core/file.h"
#include "core/log.h"
#include "gfx/texture_cache.h"
#include "scene/world_view.h"

namespace nfsu {
namespace {

// Slot-Hashes, die der Sektionslader nicht als Weltmodell auflöst (0x44590b, 0x445917):
// der Himmel und seine Umgebungskarte für die Autospiegelung (string_hash geprüft).
constexpr uint32_t kSkydomeHash = 0xbe43edbb;        // "SKYDOME"
constexpr uint32_t kSkydomeEnvmapHash = 0x72923c81;  // "SKYDOME_ENVMAP"

// Sektionen 2601..2699 sind Rennüberlagerungen je Strecke (Absperrungen, Startgrafik); 2600 gilt immer
// (BuildWantedSet 0x444b50 nimmt 2600 fest, die Strecke ergänzt ihre über 0x34154, für 1001 nur 2601).
bool is_race_overlay(int16_t id) { return id > 2600 && id < 2700; }

std::vector<uint8_t> read_range(const std::string& path, uint32_t offset, uint32_t size) {
    std::ifstream f(path, std::ios::binary);
    if (!f) throw std::runtime_error("Datei nicht lesbar: " + path);
    f.seekg(static_cast<std::streamoff>(offset));
    std::vector<uint8_t> out(size);
    if (!f.read(reinterpret_cast<char*>(out.data()), static_cast<std::streamsize>(size)))
        throw std::runtime_error(path + ": Block bei " + std::to_string(offset) + " (" + std::to_string(size) +
                                 " Byte) liegt hinter dem Dateiende");
    return out;
}

ChunkFile load_first(const std::string& dir, std::initializer_list<const char*> names) {
    for (const char* n : names) {
        const std::string p = path_join(dir, n);
        if (file_exists(p)) return ChunkFile::load(p);
    }
    throw std::runtime_error("keine der Dateien gefunden in " + dir + ": " + *names.begin());
}

Vec3 row3(const Mat4& m, int r) { return {m.m[r][0], m.m[r][1], m.m[r][2]}; }

float box_distance(Vec3 p, Vec3 lo, Vec3 hi) {
    const float dx = std::max(std::max(lo.x - p.x, 0.0f), p.x - hi.x);
    const float dy = std::max(std::max(lo.y - p.y, 0.0f), p.y - hi.y);
    const float dz = std::max(std::max(lo.z - p.z, 0.0f), p.z - hi.z);
    return std::sqrt(dx * dx + dy * dy + dz * dz);
}

}  // namespace

City::City(IDirect3DDevice9* device, TextureCache& textures, const std::string& stream_path) {
    load_block(device, textures, ChunkFile::load(stream_path));
    resolve_models();
    count_missing_textures(textures);
    log_line("Stadt %s (ohne Strecke): %u Sektionen, %u Modelle (%u Formate offen), %u Platzierungen, "
             "%u Texturen fehlen",
             stream_path.c_str(), unsigned(sections_.size()), unsigned(models_.size()), unsigned(unsupported_),
             unsigned(placement_count_), unsigned(missing_textures_.size()));
}

City::City(IDirect3DDevice9* device, TextureCache& textures, const std::string& data_dir, int track_id) {
    const std::string tracks = path_join(data_dir, "Tracks");
    const std::string id = std::to_string(track_id);

    // Region aus der Streckentabelle: TRACKS\STREAM%s.BUN und TRACKS\STREAM%s_%d.BUN (0x4496a0).
    const ChunkFile globalb = load_first(path_join(data_dir, "Global"), {"GLOBALB.BUN", "GlobalB.lzc"});
    std::string region;
    for (const TrackInfo& t : load_track_infos(globalb))
        if (t.id == track_id) region = t.region;
    if (region.empty()) throw std::runtime_error("Strecke " + id + " steht nicht in GLOBALB (0x34201)");

    stream_ = load_track_stream(ChunkFile::load(path_join(tracks, "TRACKB" + id + ".lzc")), track_id);
    has_track_ = true;

    // Texturen, die das Spiel während eines Rennens ohnehin geladen hat und auf die Stadtmodelle verweisen:
    // GLOBALB (GameFlow 0x448650), INGAMEB (Rennen) und TEX%dTRACK.BIN (0x44952b: Himmel SKY_OVERCASTA*,
    // Streckenkarte). In STREAML1RA verweisen 24 Textur-Hashes auf Pakete außerhalb der STREAM-Datei.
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
        // Ausrichtung der Chunk-Daten bezieht sich auf den Dateianfang; Blöcke beginnen auf 0x800.
        load_block(device, textures,
                   ChunkFile::from_bytes(read_range(files[row.file_index], row.offset, row.size), row.name));
        ++blocks;
    }
    resolve_models();
    count_missing_textures(textures);
    log_line("Stadt %s (Strecke %d, %s): %u Blöcke, %u Sektionen, %u Modelle (%u Formate offen), %u Platzierungen, "
             "%u Grenzpolygone, %u Texturen fehlen, Himmel %s",
             region.c_str(), track_id, files[1].c_str(), unsigned(blocks), unsigned(sections_.size()),
             unsigned(models_.size()), unsigned(unsupported_), unsigned(placement_count_),
             unsigned(stream_.boundaries.size()), unsigned(missing_textures_.size()), sky_ ? "ja" : "nein");
}

bool City::section_wanted(int16_t id) const {
    if (!is_race_overlay(id)) return true;
    return std::find(stream_.always.begin(), stream_.always.end(), id) != stream_.always.end();
}

void City::load_block(IDirect3DDevice9* device, TextureCache& textures, const ChunkFile& file) {
    textures.add_all(load_texture_packs(file));
    materials_.add_all(load_texture_materials(file));

    for (const Solid& s : load_solids(file)) {
        if (models_.count(s.hash)) continue;
        if (!Model::supports(s)) {
            if (s.vertex_count) ++unsupported_;  // ohne Vertices: Platzhalter wie "__DELETEME"
            continue;
        }
        models_.emplace(s.hash, std::make_unique<Model>(device, s));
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
            out.world = (p.flags & placement_flag::WorldSpace) ? Mat4::identity() : p.world;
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
    // TextureCache liefert für unbekannte Hashes die weiße Ersatztextur, dieselbe wie für Hash 0.
    IDirect3DTexture9* fallback = textures.find(0);
    missing_textures_.clear();
    std::unordered_map<uint32_t, bool> seen;
    for (const auto& [id, sec] : sections_) {
        for (const Slot& slot : sec.slots) {
            for (const Model* m : slot.models) {
                if (!m) continue;
                for (uint32_t t : m->texture_hashes())
                    if (seen.emplace(t, true).second && textures.find(t) == fallback) missing_textures_.push_back(t);
            }
        }
    }
}

void City::draw_sky(IDirect3DDevice9* device, const TextureCache& textures, const CityView& view) {
    // Kuppel mit 6.256 m Radius um (-692, 2132, 0): eigene ferne Projektion, ohne Tiefe, vor allem anderen.
    Mat4 proj = view.projection;
    const float zn = 1.0f, zf = 20000.0f;
    proj.m[2][2] = zf / (zf - zn);
    proj.m[3][2] = -zn * zf / (zf - zn);
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&proj));
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_FALSE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    sky_->draw_world(device, textures, materials_, sky_world_, WorldPass::Opaque);
    sky_->draw_world(device, textures, materials_, sky_world_, WorldPass::Blended);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ZENABLE, D3DZB_TRUE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&view.projection));
}

void City::draw(IDirect3DDevice9* device, const TextureCache& textures, const CityView& view) {
    stats_ = CityDrawStats{};
    // Gezeichnet wird mit genau den Matrizen, nach denen auch ausgewählt wird.
    device->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view.view));
    device->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&view.projection));

    // Sektionswahl (0x446400). Ohne Streckendaten: alles Geladene.
    std::vector<int16_t> ids;
    if (has_track_) {
        int b = -1;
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

    if (sky_ && has_track_) {
        draw_sky(device, textures, view);
        stats_.sky = true;
    }

    const Frustum frustum(view.view * view.projection);
    const float focal = view.projection.m[0][0] * view.viewport_width * 0.5f;  // 0x40dcb0
    items_.clear();
    for (int16_t id : ids) {
        auto it = sections_.find(id);
        if (it == sections_.end()) continue;
        const Section& sec = it->second;
        for (const Placement& p : sec.placements) {
            if (!placement_visible(view.flags, p.flags)) {
                ++stats_.culled_mask;
                continue;
            }
            const Slot& slot = sec.slots[p.slot];
            const int size = projected_size(view.eye, view.forward, p.position, slot.radius, focal);
            bool present[6];
            for (int l = 0; l < 6; ++l) present[l] = slot.models[l] != nullptr;
            const int lod = choose_lod(slot.lod.min_size, present, size);
            if (lod < 0) {
                ++stats_.culled_lod;
                continue;
            }
            if (!frustum.intersects(p.lo, p.hi) ||
                (view.max_distance > 0 && box_distance(view.eye, p.lo, p.hi) > view.max_distance)) {
                ++stats_.culled_frustum;
                continue;
            }
            items_.push_back({slot.models[lod], &p.world});
        }
    }
    stats_.placements = items_.size();

    device->SetRenderState(D3DRS_CULLMODE, D3DCULL_NONE);
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    for (const DrawItem& d : items_) d.model->draw_world(device, textures, materials_, *d.world, WorldPass::Opaque);
    // Gemischte Flächen schreiben keine Tiefe (0x40f53e: ZWRITE 0 außer Auto-Effekt).
    device->SetRenderState(D3DRS_ZWRITEENABLE, FALSE);
    for (const DrawItem& d : items_) d.model->draw_world(device, textures, materials_, *d.world, WorldPass::Blended);

    // Zustand für nachfolgende Zeichner (Auto) zurücksetzen.
    device->SetRenderState(D3DRS_ZWRITEENABLE, TRUE);
    device->SetRenderState(D3DRS_ALPHABLENDENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHATESTENABLE, FALSE);
    device->SetRenderState(D3DRS_ALPHAREF, 0x40);
    device->SetTextureStageState(0, D3DTSS_ALPHAOP, D3DTOP_SELECTARG1);
}

void City::draw(IDirect3DDevice9* device, const TextureCache& textures, Vec3 eye, float max_distance) {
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
