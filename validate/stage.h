#pragma once
// Bühne der Validierung: was gerade geladen ist (Stadt, Route, Auto), die Kamera und das Zeichnen eines Bildes.
// Szenario-Befehle (main.cpp) und das Massen-Rendering steuern nur diese Klasse.
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <unordered_set>
#include <vector>

#include "core/math.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "scene/car_model.h"
#include "scene/city.h"

namespace nfsu::validate {

class Offscreen;

// Meldet Befunde und Zahlen an den laufenden Arbeitsschritt (Ergebnisdatei).
struct StageEvents {
    std::function<void(const std::string& severity, const std::string& message)> issue;
    std::function<void(const std::string& key, const std::string& value)> stat;
    // Textur eines gezeigten Teils fehlt in allen geladenen Paketen (name leer, wenn unbekannt).
    std::function<void(uint32_t hash, const std::string& name)> missing_texture;
};

struct Bounds {
    Vec3 min{1e30f, 1e30f, 1e30f}, max{-1e30f, -1e30f, -1e30f};
    bool valid() const { return min.x <= max.x; }
    void add(Vec3 p);
    Vec3 center() const { return (min + max) * 0.5f; }
    float radius() const;
};

class Stage {
public:
    Stage(Offscreen& gfx, std::string game_dir, StageEvents events);
    ~Stage();

    void load_car(const std::string& car);
    void load_track(const std::string& id);
    void unload();
    // Leere Bühne für den nächsten Schritt: Auto, Route und Kamera weg, die Stadt bleibt nur im Cache.
    void reset();

    void camera_node(int index);
    void camera_route(double percent);
    void camera_orbit(float yaw_deg, float pitch_deg, float distance_factor);
    void camera_overview();
    void camera_at(Vec3 eye, Vec3 target);

    // Ein Bild zeichnen (in den Bildpuffer, ohne Present).
    void render();

    // Zahlen für "expect": textures, car_parts, city_models, city_placements, city_sections, route_nodes.
    // false, wenn die Metrik unbekannt ist.
    bool metric(const std::string& name, double& out) const;

    // Erweiterungspunkt: wird bei "wait" je Simulationsschritt aufgerufen (später Physik, KI, Menüs).
    std::vector<std::function<void(float dt)>> updaters;

private:
    struct Part {
        std::unique_ptr<Model> model;
        Mat4 local;  // Lage im Auto (Raster bei Teilebibliotheken)
        Bounds bounds;
    };

    bool load_car_model(const std::string& car);
    void load_car_textures(const std::string& cars, const std::string& dir);
    std::vector<const Solid*> choose_solids(const std::vector<Solid>& solids, const std::string& car, bool library);
    size_t add_parts(const std::vector<const Solid*>& chosen, std::unordered_set<uint32_t>& missing);
    void lay_out_library();
    void report_missing_textures(const std::string& car, const std::unordered_set<uint32_t>& missing);
    void place_car();
    Bounds car_world_bounds() const;
    Vec3 route_point(size_t index) const;

    Offscreen& gfx_;
    std::string game_dir_;
    StageEvents events_;

    // Stadt: bleibt geladen, solange die nächste Strecke dieselbe STREAM-Datei nutzt.
    std::unique_ptr<TextureCache> world_textures_;
    std::unique_ptr<City> city_, overlay_;
    std::string city_path_;
    bool city_active_ = false;  // geladen und von der aktuellen Strecke benutzt
    std::string track_id_;
    std::vector<Vec3> route_;

    std::unique_ptr<TextureCache> car_textures_;
    std::unordered_set<uint32_t> car_texture_hashes_;
    std::vector<Part> car_;
    // Rennauto wie im Spiel (assemble_car, car.efx); sonst die Solids über gfx/Model (Teilebibliotheken).
    std::unique_ptr<CarCatalog> catalog_;
    std::unique_ptr<CarModel> car_model_;
    Bounds car_model_bounds_;
    size_t car_part_count_ = 0;
    Mat4 car_world_ = Mat4::identity();

    Vec3 eye_{8, 8, 4}, target_{0, 0, 0.5f};
    float near_ = 0.5f, far_ = 1500.0f, draw_distance_ = 600.0f;
};

}  // namespace nfsu::validate
