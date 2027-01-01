#pragma once
// Hintergrundszene des Frontends: das Auto fährt durch einen Tunnel (Hauptmenü, Autowahl, Garage).
// Spezifikation nach dem Original (Szenenobjekt 0x746dd0, Init 0x4ada60, Straße 0x4ae530/0x4ae650, Tempo
// 0x4ae222..0x4ae381, Kamera SelectCarCameraMover 0x486c80/0x4870c0/0x487680), am Dekompilat des Caliko06-Klons
// (Commit 78f6fc3) gelesen; Einzelheiten in docs/frontend/hintergrundszene.md Abschnitt "Hintergrundszene".
//
// Sky, five road segments, speed with ramp and sway, camera from the parameter set; wet road (planar reflection of
// TRFE_ROAD02_Z and the mirrored car), environment map faces (TRFE_ROAD02_Y), flares of the ceiling lamps and drive
// off / drive in on a car change.
#include <array>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "assets/solid.h"
#include "core/math.h"
#include "fx/lamp_flares.h"
#include "gfx/gfx_device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"

namespace nfsu {

class WorldShaders;

namespace fx {
class EffectsRenderer;
class PostProcess;
}  // namespace fx

// Parametersatz der Frontend-Kamera (SelectCarCameraMover +0x40, 16 floats, hier die benutzten).
struct FeCameraParams {
    float elevation = 93;         // P0, Grad, 85..140
    float yaw = 115;              // P1, Grad
    float distance = 6;           // P2
    float roll = 0;               // P3, Grad
    float fov = 45;               // P4, Grad, horizontal (Caliko06 flare_re.md §1/§2)
    Vec3 offset = {0, 0.75f, 0};  // P8..P10
    Vec3 target = {0, 0, 0.75f};  // P12..P14

    static FeCameraParams orbit();    // Standard der Autowahl/Garage (Konstruktor 0x486c80, .rdata 0x6b6cf4)
    static FeCameraParams preset0();  // Hauptmenü, "dramatisch" fest (Literale im Konstruktor 0x486c80)
    // Fester Satz aus den elf Werten einer Magazin-Pose (Modus 5, 0x487b20 aus 0x4b07b8..0x4b0808).
    static FeCameraParams pose(const std::array<float, 11>& v);
    bool operator==(const FeCameraParams& o) const;
    static FeCameraParams blend(const FeCameraParams& a, const FeCameraParams& b, float s);  // Winkel kürzester Weg
};

// Auge der Kamera: eye = Rz(-P1) * Rx(-P0) * (-P8, -P9, -(P10 + P2)) (Matrixkette 0x487680; Deutung vermutet,
// Standard ergibt Augenhöhe 1,06 m bei 6,05 m Abstand). Blick auf das Ziel, um P3 gerollt.
Vec3 fe_camera_eye(const FeCameraParams& p);
Mat4 fe_camera_view(const FeCameraParams& p);
// Dauer eines Kameraübergangs: (|dP0| + |dP1| + 2 |dP4|) * 0,0055 s, mindestens 0,3 s (FUN_00487ee0).
float fe_camera_transition_seconds(const FeCameraParams& from, const FeCameraParams& to);

// Leerlauf-Orbit der Autowahl und Garage (Disassembly 0x4b0a48..0x4b0b79): Nach 30 s ohne Eingabe dreht die Kamera um
// das Auto, Gier 9 Grad/s (0,15 * 60), dazu die Elevation mit 29 s Periode, höchstens 1,5 Grad/s (0,05 * 60 *
// clamp(sin, -0,5, 0,5)), begrenzt auf 85..140 Grad. Jede Eingabe, jeder Moduswechsel und jeder Autowechsel setzt
// zurück. Rein, ohne Gerät testbar. Beginn der Sinuskurve bei Leerlaufbeginn (vermutet: das Original nimmt die
// Gesamtzeit), damit die Kamera ohne Sprung anläuft.
struct FeIdleOrbit {
    static constexpr float kThreshold = 30.0f;  // 0x6b6b00; 120 s mit gesetztem Merker [S14 0x735e7c], nicht nachgebaut
    float idle = 0;                             // s seit der letzten Eingabe
    float yaw = 0;                              // aufgelaufene Drehung in Grad (auf die Basis der Kamera addieren)
    float elevation = 0;                        // aufgelaufene Neigung in Grad
    bool active() const { return idle >= kThreshold; }
    void reset() { *this = FeIdleOrbit(); }
    // base: Kamera ohne Orbit (für die Grenzen der Elevation).
    void update(float dt, const FeCameraParams& base);
};

// Tempo der Szene (km/h): nähert sich dem Ziel mit 10 km/h je Sekunde, dazu Pendeln aus zwei Sinuskurven,
// ab 20 km/h voll, unter 5 km/h aus. Rein, ohne Gerät testbar.
struct FeRoadMotion {
    float speed_kmh = 0;  // geglättetes Grundtempo
    float position = 0;   // Straßenweg in m, mod 200
    float distance = 0;   // gesamter Weg (Räder)
    float time = 0;
    void update(float dt, float target_kmh);
    float shown_kmh() const;  // mit Pendeln
};

// Car change (GarageMainScreen 0x4b0340, state screen+0xec): the camera moves down, the old car leaves with constant
// acceleration (x = a/2 t^2, a = 2 * 25 m / (1.5 s)^2), the new one comes in from -15 m in 1.5 s (0x4b01c0, 0x4b0270).
// Pure, testable without a device.
struct FeCarSwap {
    enum class State { Idle, Waiting, Leaving, Entering };
    static constexpr float kSeconds = 1.5f;  // 0x6b6b3c, 0x6b6b40
    State state = State::Idle;
    float t = 0;
    float x = 0;       // offset of the car along the road, m
    float travel = 0;  // distance the car covered by itself (wheels)
    // Another car is wanted. Without a car on screen it drives straight in.
    void request(bool have_car);
    // camera_ready: the camera finished its move (Waiting -> Leaving).
    // Returns true in the step in which the old car is gone: load the new one now.
    bool update(float dt, bool camera_ready);
};

// One camera of the scene. width: width of the render target in pixels (size of the flares).
struct FeView {
    Mat4 view, projection;
    float width = 640;
};

class FrontEndScene {
public:
    ~FrontEndScene();
    // Solids aus FrontEnd/FrontB.lzc, Texturen aus FrontEnd/Road_Segment.bin, fehlende aus Global/GLOBALB.BUN.
    // Wirft, wenn die Dateien fehlen.
    FrontEndScene(GfxDevice* device, const std::string& data_dir);
    FrontEndScene(const FrontEndScene&) = delete;
    FrontEndScene& operator=(const FrontEndScene&) = delete;
    FrontEndScene(FrontEndScene&&) = delete;
    FrontEndScene& operator=(FrontEndScene&&) = delete;

    // Texturen und Zeichenzustände der Szene (für Prüfungen).
    const TextureCache& textures() const { return textures_; }
    const MaterialTable& materials() const { return materials_; }
    // Alle Texturen, die die gezeichneten Solids verlangen.
    const std::vector<uint32_t>& used_textures() const { return used_textures_; }

    FeRoadMotion& motion() { return motion_; }
    const FeRoadMotion& motion() const { return motion_; }
    // Himmel und Straße mit gesetzter Ansicht und Projektion (vor dem Auto zeichnen).
    void draw(GfxDevice* device, const FeView& view);

    // Wet road (RenderFrameMain 0x409580, view 4): 320 x 240 with the pre-mirrored road TRFE_ROAD02_Z, the car
    // mirrored by draw_car (may be empty) and the lamp flares in mode 2. draw() then lays it on the road. Target,
    // depth and viewport are restored. Call before draw() with the same view.
    void draw_reflection(GfxDevice* device, const FeView& view, const std::function<void()>& draw_car);
    // One face of the cars' environment map (views 10..15): road TRFE_ROAD02_Y and lamp flares in mode 1. The sky
    // stays empty: FrontB.lzc has no SKYDOME_ENVMAP.
    void draw_environment(GfxDevice* device, const FeView& view) const;
    // Route the main view's flares through the shared race trail target until end_light_streaks().
    [[nodiscard]] bool begin_light_streaks(GfxDevice* device, uint32_t clear_argb, float dt);
    void end_light_streaks();
    void reset_light_streaks();
    // Ceiling lamps (flare type 9 at the markers TRFE_ROAD02_FLARE) and the lights of the cars, after road and cars.
    void draw_flares(GfxDevice* device, const FeView& view, const std::vector<fx::FlareLight>& car_lights) const;
    // Ceiling lamps of the player view at the current road position.
    std::vector<fx::FlareLight> lamps(int sides = 2) const;
    bool wet_road() const { return wet_; }  // a road mesh uses worldreflect

private:
    using Models = std::vector<std::unique_ptr<Model>>;
    // 2 sides + 1 segments of one variant; reflection: texture for the worldreflect meshes (else fixed function).
    struct RoadPass {
        const Models* models;
        int sides;
        GfxTexture* reflection;
    };

    // Variants of the road per render pass and the lamp markers.
    void load_variants(GfxDevice* device, const std::vector<Solid>& solids, const std::string& data_dir);
    // Was Road_Segment.bin nicht hat: aus GLOBALB.BUN, sonst durchsichtig (siehe .cpp).
    void add_shared_textures(const std::string& data_dir);
    std::unique_ptr<Model> make_model(GfxDevice* device, const Solid& solid);
    // One mesh of one road segment.
    struct RoadMesh {
        const Model& model;
        Mat4 world;
        WorldPass pass = WorldPass::Opaque;
        GfxTexture* reflection = nullptr;  // set: a wet mesh, drawn with worldreflect
    };
    void draw_road(GfxDevice* device, const RoadPass& road, const FeView& view) const;
    void draw_dry(GfxDevice* device, const RoadMesh& mesh, const FeView& view) const;
    void draw_wet(GfxDevice* device, const RoadMesh& mesh, const FeView& view) const;
    float segment_x(int k, int sides) const;

    TextureCache textures_;
    MaterialTable materials_;
    std::vector<uint32_t> used_textures_;
    std::vector<std::unique_ptr<Model>> segment_;  // TRFE_ROAD02_A, _02_A .. _09_A
    std::unique_ptr<Model> sky_;
    std::vector<std::unique_ptr<Model>> mirror_;       // TRFE_ROAD02_Z
    std::vector<std::unique_ptr<Model>> environment_;  // TRFE_ROAD02_Y
    std::vector<std::pair<Vec3, Vec3>> lamp_markers_;  // position and axis in segment space
    std::unique_ptr<WorldShaders> shaders_;
    std::unique_ptr<fx::EffectsRenderer> flares_;
    std::unique_ptr<fx::PostProcess> post_;
    bool streaks_active_ = false;
    bool streaks_failed_ = false;
    GfxTexture* reflection_ = nullptr;  // from draw_reflection to the next draw
    bool wet_ = false;
    FeRoadMotion motion_;
};

}  // namespace nfsu
