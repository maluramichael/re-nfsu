#include "stage.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <stdexcept>

#include "assets/chunk.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "assets/track.h"
#include "core/file.h"
#include "core/hash.h"
#include "offscreen.h"
#include "scene/world_view.h"
#include "validation/inventory.h"

namespace nfsu::validate {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kFovY = 0.9f;  // wie app/main.cpp
constexpr uint32_t kClear = 0x1e222c;
constexpr size_t kMaxLibraryParts = 64;

bool starts_with(const std::string& s, const std::string& p) {
    return s.compare(0, p.size(), p) == 0;
}
bool ends_with(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

// Serienauto: Grundteil und alle Teile von KIT00 in Detailstufe A, ohne Räder.
// Übernommen aus app/main.cpp (is_stock_part), dort im anonymen Namensraum und deshalb hier wiederholt.
bool is_stock_part(const std::string& car, const std::string& name) {
    if (name == car + "_BASE_A") return true;
    return starts_with(name, car + "_KIT00_") && ends_with(name, "_A") && name.find("WHEEL") == std::string::npos;
}

// Positionen sind in beiden Vertexformaten (24 und 36 Byte) die ersten 12 Byte (gfx/model.cpp).
Bounds solid_bounds(const Solid& s) {
    Bounds b;
    if (s.vertex_stride < 12) return b;
    for (size_t off = 0; off + 12 <= s.vertices.size(); off += s.vertex_stride) {
        Vec3 p;
        std::memcpy(&p, s.vertices.data() + off, 12);
        b.add(p);
    }
    return b;
}

Mat4 translation(Vec3 t) {
    Mat4 m = Mat4::identity();
    m.m[3][0] = t.x;
    m.m[3][1] = t.y;
    m.m[3][2] = t.z;
    return m;
}

std::string hex(uint32_t v) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "0x%08x", v);
    return buf;
}

}  // namespace

void Bounds::add(Vec3 p) {
    min = {std::min(min.x, p.x), std::min(min.y, p.y), std::min(min.z, p.z)};
    max = {std::max(max.x, p.x), std::max(max.y, p.y), std::max(max.z, p.z)};
}

float Bounds::radius() const {
    const Vec3 d = max - min;
    return 0.5f * std::sqrt(dot(d, d));
}

Stage::Stage(Offscreen& gfx, std::string game_dir, StageEvents events)
    : gfx_(gfx), game_dir_(std::move(game_dir)), events_(std::move(events)) {}

Stage::~Stage() = default;

void Stage::unload() {
    reset();
    city_.reset();
    world_textures_.reset();
    city_path_.clear();
}

void Stage::reset() {
    car_.clear();
    car_model_.reset();
    car_part_count_ = 0;
    car_textures_.reset();
    car_texture_hashes_.clear();
    car_world_ = Mat4::identity();
    overlay_.reset();
    city_active_ = false;
    track_id_.clear();
    route_.clear();
    camera_at({8, 8, 4}, {0, 0, 0.5f});
    near_ = 0.5f;
    far_ = 1500.0f;
    draw_distance_ = 600.0f;
}

// Rennauto wie im Rennen: Teile aus der Datenbank, Lack, Räder, car.efx. false, wenn das Auto dort fehlt.
bool Stage::load_car_model(const std::string& car) {
    try {
        if (!catalog_) catalog_ = std::make_unique<CarCatalog>(game_dir_);
        const CarAssembly assembly = assemble_car(*catalog_, car);
        catalog_->upload_textures(*car_textures_);
        car_model_ = std::make_unique<CarModel>(gfx_.gfx(), *car_textures_, assembly);
        car_model_bounds_ = Bounds{};
        car_model_bounds_.add(assembly.bounds_min);
        car_model_bounds_.add(assembly.bounds_max);
        car_part_count_ = assembly.pieces.size();
        events_.stat("car_parts", std::to_string(car_part_count_));
        events_.stat("car_render", "car.efx");
        return true;
    } catch (const std::exception& e) {
        car_model_.reset();
        events_.issue("info", car + ": nicht als Rennauto baubar (" + e.what() + "), zeige die Solids über gfx/Model");
        return false;
    }
}

void Stage::load_car(const std::string& car) {
    car_.clear();
    car_model_.reset();
    car_part_count_ = 0;
    car_texture_hashes_.clear();
    car_textures_ = std::make_unique<TextureCache>(gfx_.gfx());
    if (!validation::is_part_library(car) && load_car_model(car)) {
        place_car();
        return;
    }
    const std::string cars = path_join(game_dir_, "Cars");
    const std::string dir = path_join(cars, car);
    if (!file_exists(path_join(dir, "GEOMETRY.BIN")))
        throw std::runtime_error("Auto fehlt: Cars/" + car + "/GEOMETRY.BIN");
    load_car_textures(cars, dir);

    const std::vector<Solid> solids = load_solids(ChunkFile::load(path_join(dir, "GEOMETRY.BIN")));
    const bool library = validation::is_part_library(car);
    const std::vector<const Solid*> chosen = choose_solids(solids, car, library);
    std::unordered_set<uint32_t> missing;
    const size_t unsupported = add_parts(chosen, missing);
    if (library) lay_out_library();
    car_part_count_ = car_.size();
    events_.stat("car_parts", std::to_string(car_.size()));
    events_.stat("car_render", "gfx/model");
    events_.stat("car_textures", std::to_string(car_texture_hashes_.size()));
    if (unsupported)
        events_.issue("warnung", std::to_string(unsupported) + " Solids mit Vertexformat, das gfx/model nicht kennt");
    if (!missing.empty()) report_missing_textures(car, missing);
    place_car();
}

// The car's own textures and the shared pack Cars/TEXTURES.BIN (paints of the traffic cars, logos,
// Caliko06 docs/re/car_assets.md line 13).
void Stage::load_car_textures(const std::string& cars, const std::string& dir) {
    for (const std::string& pack : {path_join(dir, "TEXTURES.BIN"), path_join(cars, "TEXTURES.BIN")}) {
        if (!file_exists(pack)) continue;
        const std::vector<TextureImage> images = load_texture_packs(ChunkFile::load(pack));
        for (const TextureImage& t : images) car_texture_hashes_.insert(t.hash);
        car_textures_->add_all(images);
    }
}

// The stock parts; without them every solid ending in _A, else all of them.
std::vector<const Solid*> Stage::choose_solids(const std::vector<Solid>& solids, const std::string& car, bool library) {
    std::vector<const Solid*> chosen;
    if (!library)
        for (const Solid& s : solids)
            if (is_stock_part(car, s.name)) chosen.push_back(&s);
    if (chosen.empty()) {
        for (const Solid& s : solids)
            if (ends_with(s.name, "_A")) chosen.push_back(&s);
        if (chosen.empty())
            for (const Solid& s : solids) chosen.push_back(&s);
        if (!library)
            events_.issue("info", "keine Serienteile " + car + "_KIT00_*_A, zeige alle " +
                                      std::to_string(chosen.size()) + " Solids mit Endung _A");
    }
    if (library && chosen.size() > kMaxLibraryParts) chosen.resize(kMaxLibraryParts);
    return chosen;
}

// Returns how many solids gfx/model cannot draw. missing: texture hashes no loaded pack has.
size_t Stage::add_parts(const std::vector<const Solid*>& chosen, std::unordered_set<uint32_t>& missing) {
    size_t unsupported = 0;
    for (const Solid* s : chosen) {
        if (!Model::supports(*s)) {
            ++unsupported;
            continue;
        }
        Part p;
        p.model = std::make_unique<Model>(gfx_.gfx(), *s);
        p.local = Mat4::identity();
        p.bounds = solid_bounds(*s);
        for (const MeshGroup& g : s->groups)
            if (g.texture_slot < s->texture_hashes.size() &&
                !car_texture_hashes_.count(s->texture_hashes[g.texture_slot]))
                missing.insert(s->texture_hashes[g.texture_slot]);
        car_.push_back(std::move(p));
    }
    return unsupported;
}

// Part library: the parts side by side in a grid instead of all at the origin.
void Stage::lay_out_library() {
    float cell = 0.5f;
    for (const Part& p : car_)
        if (p.bounds.valid()) cell = std::max(cell, 2.2f * p.bounds.radius());
    const int columns = std::max(1, int(std::ceil(std::sqrt(double(car_.size())))));
    for (size_t k = 0; k < car_.size(); ++k) {
        Part& p = car_[k];
        const Vec3 c = p.bounds.valid() ? p.bounds.center() : Vec3{};
        // NOLINTNEXTLINE(bugprone-integer-division): row number, integer on purpose
        const Vec3 slot = {float(int(k) % columns) * cell, float(int(k) / columns) * cell, 0};
        p.local = translation(slot - c);
        if (p.bounds.valid()) p.bounds = Bounds{p.bounds.min + (slot - c), p.bounds.max + (slot - c)};
    }
}

void Stage::report_missing_textures(const std::string& car, const std::unordered_set<uint32_t>& missing) {
    // Known: the game puts <CAR>_SKIN1 together at run time (Caliko06 car_assets.md section 5);
    // BRAKES and EXHAUST use GLOBAL_SKIN1 (hash 0xdda11455, found with string_hash).
    const uint32_t skin = string_hash(car + "_SKIN1");
    const uint32_t global_skin = string_hash(std::string("GLOBAL_SKIN1"));  // at run time, else MSVC C4307
    auto name_of = [&](uint32_t h) {
        return h == skin ? car + "_SKIN1" : h == global_skin ? std::string("GLOBAL_SKIN1") : std::string();
    };
    std::string list;
    size_t shown = 0;
    for (uint32_t h : missing) {
        if (shown++ == 6) {
            list += ", ...";
            break;
        }
        list += (list.empty() ? "" : ", ") + (name_of(h).empty() ? hex(h) : name_of(h));
    }
    events_.stat("textures_missing", std::to_string(missing.size()));
    for (uint32_t h : missing) events_.missing_texture(h, name_of(h));
    const bool only_skin = missing.size() == 1 && missing.count(skin);
    events_.issue(only_skin ? "info" : "warnung",
                  std::to_string(missing.size()) + " Texturen der gezeigten Teile in keinem geladenen Paket: " + list);
}

void Stage::load_track(const std::string& id) {
    const validation::TrackFiles files = validation::resolve_track(game_dir_, id);
    if (files.stream.empty())
        throw std::runtime_error("keine STREAM*.BUN mit " + std::to_string(files.stream_size) + " Byte (TRACKB" + id +
                                 " 0x34108) gefunden");
    overlay_.reset();
    city_active_ = false;
    // Strecke mit Nummer: wie im Rennen (Region, Streamingtabellen, Himmel, world*.efx). Sonst die ganze
    // STREAM-Datei über die alte Schnittstelle.
    const bool numeric = !id.empty() && id.find_first_not_of("0123456789") == std::string::npos;
    const std::string key = numeric ? "track:" + id : files.stream;
    if (key != city_path_ || !city_) {
        // Cache erst nach erfolgreichem Laden wieder gültig: scheitert City, darf die nächste Strecke
        // mit derselben Datei nicht auf einen leeren Zeiger treffen.
        city_path_.clear();
        city_.reset();
        world_textures_ = std::make_unique<TextureCache>(gfx_.gfx());
        if (numeric) {
            try {
                city_ = std::make_unique<City>(gfx_.gfx(), *world_textures_, game_dir_, std::stoi(id));
            } catch (const std::exception& e) {
                events_.issue("warnung", "Strecke " + id + " nicht wie im Rennen ladbar (" + e.what() +
                                             "), nehme die ganze STREAM-Datei");
                world_textures_ = std::make_unique<TextureCache>(gfx_.gfx());
            }
        }
        if (!city_) city_ = std::make_unique<City>(gfx_.gfx(), *world_textures_, files.stream);
        city_path_ = city_->has_track() ? key : files.stream;
    }
    // Streckeneigene Texturen kommen in denselben Cache wie die der Stadt (TextureCache kennt keine Ebenen);
    // gleiche Hashes überschreibt die zuletzt geladene Strecke. Fehler hier kosten nur diesen Teil.
    try {
        if (!files.textures.empty()) world_textures_->add_all(load_texture_packs(ChunkFile::load(files.textures)));
    } catch (const std::exception& e) {
        events_.issue("fehler", "TEX" + id + "TRACK.BIN: " + e.what());
    }
    try {
        if (!city_->has_track() && !files.stream_overlay.empty())
            overlay_ = std::make_unique<City>(gfx_.gfx(), *world_textures_, files.stream_overlay);
    } catch (const std::exception& e) {
        events_.issue("fehler", "Streckenteil " +
                                    files.stream_overlay.substr(files.stream_overlay.find_last_of("\\/") + 1) + ": " +
                                    e.what());
    }
    route_ = load_track_path(ChunkFile::load(files.trackb));
    track_id_ = id;
    city_active_ = true;

    events_.stat("stream", files.stream.substr(files.stream.find_last_of("\\/") + 1));
    events_.stat("world_render", city_->has_track() ? "world.efx" : "alt");
    events_.stat("city_models", std::to_string(city_->model_count()));
    events_.stat("city_placements", std::to_string(city_->placement_count()));
    events_.stat("route_nodes", std::to_string(route_.size()));
    if (overlay_) events_.stat("overlay_placements", std::to_string(overlay_->placement_count()));
    place_car();
}

Vec3 Stage::route_point(size_t index) const {
    Vec3 p = route_.at(index);
    p.z = city_active_ ? city_->height_near(p) : 0.0f;  // Route hat nur x/y (Caliko06 track.md "Structures")
    return p;
}

void Stage::place_car() {
    car_world_ = Mat4::identity();
    if ((car_.empty() && !car_model_) || route_.size() < 2) return;
    const Vec3 start = route_point(0);
    const Vec3 dir = normalize(route_[1] - route_[0]);
    // Auto entlang der Route drehen (x vorn angenommen, wie app/main.cpp ohne Drehung; nicht belegt).
    car_world_ = Mat4::identity();
    car_world_.m[0][0] = dir.x;
    car_world_.m[0][1] = dir.y;
    car_world_.m[1][0] = -dir.y;
    car_world_.m[1][1] = dir.x;
    car_world_.m[3][0] = start.x;
    car_world_.m[3][1] = start.y;
    car_world_.m[3][2] = start.z;
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.1f %.1f %.1f", start.x, start.y, start.z);
    events_.stat("car_position", buf);
}

Bounds Stage::car_world_bounds() const {
    Bounds b;
    std::vector<Bounds> parts;
    parts.reserve(car_.size() + 1);
    for (const Part& p : car_) parts.push_back(p.bounds);
    if (car_model_) parts.push_back(car_model_bounds_);
    for (const Bounds& pb : parts) {
        if (!pb.valid()) continue;
        for (int corner = 0; corner < 8; ++corner) {
            const Vec3 c = {corner & 1 ? pb.max.x : pb.min.x, corner & 2 ? pb.max.y : pb.min.y,
                            corner & 4 ? pb.max.z : pb.min.z};
            const Mat4& w = car_world_;
            b.add({c.x * w.m[0][0] + c.y * w.m[1][0] + c.z * w.m[2][0] + w.m[3][0],
                   c.x * w.m[0][1] + c.y * w.m[1][1] + c.z * w.m[2][1] + w.m[3][1],
                   c.x * w.m[0][2] + c.y * w.m[1][2] + c.z * w.m[2][2] + w.m[3][2]});
        }
    }
    return b;
}

void Stage::camera_node(int index) {
    if (route_.size() < 2) throw std::runtime_error("keine Route geladen (load track)");
    if (index < 0 || size_t(index) >= route_.size())
        throw std::runtime_error("Knoten " + std::to_string(index) + " außerhalb 0.." +
                                 std::to_string(route_.size() - 1));
    const size_t i = size_t(index);
    const size_t a = i + 1 < route_.size() ? i : i - 1;
    const Vec3 dir = normalize(route_[a + 1] - route_[a]);
    const Vec3 at = route_point(i);
    // Wie app/main.cpp: 12 m hinter dem Knoten, 4 m hoch.
    camera_at(at - dir * 12.0f + Vec3{0, 0, 4.0f}, at + dir * 6.0f + Vec3{0, 0, 1.0f});
    near_ = 0.5f;
    far_ = 1500.0f;
    draw_distance_ = 600.0f;
}

void Stage::camera_route(double percent) {
    if (route_.size() < 2) throw std::runtime_error("keine Route geladen (load track)");
    const double p = std::min(100.0, std::max(0.0, percent));
    camera_node(int(std::lround(p / 100.0 * double(route_.size() - 1))));
}

void Stage::camera_orbit(float yaw_deg, float pitch_deg, float distance_factor) {
    Bounds b = car_world_bounds();
    if (!b.valid()) {
        if (route_.empty()) throw std::runtime_error("nichts geladen, um das die Kamera kreisen kann");
        const Vec3 p = route_point(0);
        b.add(p - Vec3{5, 5, 0});
        b.add(p + Vec3{5, 5, 3});
    }
    const float r = std::max(0.5f, b.radius());
    const float dist = r / std::sin(kFovY * 0.5f) * 0.8f * distance_factor;
    const float yaw = yaw_deg * kPi / 180.0f, pitch = pitch_deg * kPi / 180.0f;
    const Vec3 c = b.center();
    camera_at(c + Vec3{std::cos(yaw) * std::cos(pitch), std::sin(yaw) * std::cos(pitch), std::sin(pitch)} * dist, c);
    near_ = std::max(0.05f, dist - 3.0f * r) * 0.5f;
    far_ = city_active_ ? 1500.0f : dist + 4.0f * r + 50.0f;
    draw_distance_ = 600.0f;
}

void Stage::camera_overview() {
    if (route_.empty()) throw std::runtime_error("keine Route geladen (load track)");
    Bounds b;
    for (size_t i = 0; i < route_.size(); ++i) b.add(route_point(i));
    const Vec3 c = b.center();
    const float extent = std::max(50.0f, std::max(b.max.x - b.min.x, b.max.y - b.min.y));
    // Schräg von oben (Blick genau senkrecht würde den Oben-Vektor (0, 0, 1) entarten lassen).
    camera_at(c + Vec3{0, -extent * 0.55f, extent * 0.85f}, c);
    near_ = 2.0f;
    far_ = extent * 4.0f;
    draw_distance_ = 1e9f;
}

void Stage::camera_at(Vec3 eye, Vec3 target) {
    eye_ = eye;
    target_ = target;
}

void Stage::render() {
    GfxDevice* device = gfx_.gfx();
    if (!gfx_.begin(kClear)) throw std::runtime_error("Grafikgerät nicht bereit (verloren?)");
    const Mat4 view = Mat4::look_at(eye_, target_, {0, 0, 1});
    const Mat4 proj = Mat4::perspective(kFovY, float(gfx_.width()) / float(gfx_.height()), near_, far_);
    CarScene scene;
    scene.view = view;
    scene.projection = proj;
    CarPose pose;
    pose.body = car_world_;
    auto draw_car = [&](GfxDevice* d) {
        if (car_model_) car_model_->draw(d, *car_textures_, scene, pose);
        for (const Part& p : car_) p.model->draw(d, *car_textures_, p.local * car_world_, view, proj);
    };
    CityView v;
    v.eye = eye_;
    v.forward = normalize(target_ - eye_);
    v.view = view;
    v.projection = proj;
    v.viewport_width = float(gfx_.width());
    v.flags = player_view_flags(false);
    v.max_distance = draw_distance_ < 1e8f ? draw_distance_ : 0.0f;
    v.time = 0;
    if (city_active_ && city_->has_track()) {
        // Wie das Rennen: Weltdarstellung nach world*.efx, Autos an der Stelle von RenderFrameMain 0x409580.
        v.draw_cars = draw_car;
        city_->draw(device, *world_textures_, v);
    } else {
        if (city_active_) city_->draw(device, *world_textures_, v);
        if (overlay_) overlay_->draw(device, *world_textures_, v);
        draw_car(device);
    }
    gfx_.end();
}

bool Stage::metric(const std::string& name, double& out) const {
    if (name == "textures")
        out = double((world_textures_ ? world_textures_->size() : 0) + (car_textures_ ? car_textures_->size() : 0));
    else if (name == "car_parts")
        out = double(car_part_count_);
    else if (name == "city_models")
        out = city_active_ ? double(city_->model_count()) : 0;
    else if (name == "city_placements")
        out = city_active_ ? double(city_->placement_count()) : 0;
    else if (name == "city_sections")
        out = city_active_ ? double(city_->section_count()) : 0;
    else if (name == "route_nodes")
        out = double(route_.size());
    else
        return false;
    return true;
}

}  // namespace nfsu::validate
