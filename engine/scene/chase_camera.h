#pragma once
// Die Kamera im Rennen, zusammengesetzt wie in Speed.exe:
//   - CubicCameraMover (scene/camera_cubic_mover.h): Verfolger-, Hauben- und Stoßstangenkamera, Typ 0x11.
//   - ImpactShake (scene/camera_shake.h): Stoß bei harten Schlägen, 0x575200 / 0x575040.
//   - JumpCamera (scene/camera_jump.h): Sprung- und Crashkamera, Sonderkameras 6 und 7.
//   - Camera noise (scene/camera_noise.h): trembles with speed, only in drag races, 0x483640.
//   - Ansicht wechseln wie Player::CyclePOV 0x42e020, Rückblick wie Ereignis 0x76 (0x431ad8).
// Eingaben: Fahrzeugzustand (ChaseTarget) und Spielzeit dt. Ausgaben: Ansicht (eye, look_target, view),
// Sichtfeld (fov16, fov_y, projection) und der Zeitfaktor der Zeitlupe (time_scale).
//
// Ein Sichtfeld abhängig vom Tempo gibt es im Original nicht: Ziel des Sichtfelds ist allein die Tabelle
// 0x6fbdf4 je Ansicht (0x48bbed), das Sichtfeld gleitet beim Ansichtswechsel über 0.75 s (fov_time).
#include <array>
#include <cstdint>
#include <optional>

#include "core/math.h"
#include "physics/car_info.h"
#include "scene/camera_cubic_mover.h"
#include "scene/camera_jump.h"
#include "scene/camera_shake.h"
#include "scene/camera_target.h"
#include "scene/camera_view.h"
#include "scene/drag_camera.h"

namespace nfsu {

class GroundSource;
class TrackCollision;

class ChaseCamera {
public:
    explicit ChaseCamera(const CarInfo& car);

    // Ansicht direkt setzen (Codes siehe CameraPov). Ungültige Codes werden 0.
    void set_pov(int pov);
    int pov() const { return mover_.pov(); }
    // Player::CyclePOV 0x42e020: vier Plätze aus den Optionen (0x758928 im Abbild: 0, 1, 2, 4), der vierte nur,
    // wenn [0x78a345] oder [0x7361a4] gesetzt ist (set_fourth_pov_slot); Code 3 wird zu 0.
    void cycle_pov();
    void set_fourth_pov_slot(bool on) { fourth_slot_ = on; }
    void set_pov_slots(const std::array<int, 4>& slots) { slots_ = slots; }

    // Boden und Wände: Ist ground eine TrackCollision, prüft die Kamera auch Wände und Oberflächen.
    void set_ground(const GroundSource* ground);

    // Rückblick, solange gehalten (mover+0x45).
    void set_look_back(bool on) { mover_.set_look_back(on); }
    // The road ahead for the place of the jump camera (camera_jump.h). Without it there is no jump or crash camera.
    void set_jump_road(RoadAhead road) { road_ = std::move(road), jump_.set_road(road_); }
    // Sprungkamera: Stufe 0..255 ([0x78a3fa], 0x80 Standard, 0 aus).
    void set_jump_camera_level(int level) { jump_.set_level(level); }
    // The picture trembles with speed (scene/camera_noise): in drag races.
    void set_noise(bool on) { noise_ = on; }
    // Stoß gegen ein anderes Auto (Impuls). Startet ab 35 die Crashkamera, ab 30 gilt das Auto als verunfallt.
    void notify_vehicle_impact(float impulse);

    // Kameraschnitt (Zurücksetzen, Rennstart): Die Verfolgerkamera wird neu angelegt und springt ans Ziel,
    // laufende Sonderkameras enden.
    void cut();

    void update(const ChaseTarget& target, float dt);

    Vec3 eye() const { return view_.eye; }
    // Blickpunkt. Enthält den Kamerastoß (der Punkt liegt dann auf der gedrehten Blickachse), damit ein
    // Look-at aus eye() und look_target() dasselbe Bild zeigt wie view() bis auf die Rollachse.
    Vec3 look_target() const { return look_target_; }
    Vec3 up() const { return view_.up; }
    Mat4 view() const { return view_.view; }
    uint16_t fov16() const { return view_.fov; }
    // Vertikales Sichtfeld (rad) bei 4:3 nach BuildProjection 0x40dd00.
    float fov_y() const { return vertical_fov(view_.fov, 4.0f, 3.0f); }
    // Projektion wie das Spiel für ein Bild der Größe width x height (waagrechtes Feld fest).
    Mat4 projection(float width, float height) const;
    float near_plane() const { return view_.near_plane; }
    float far_plane() const { return view_.far_plane; }

    // Zeitlupe der Sonderkameras: Faktor für die Spielzeit (1 normal, 0.4 im Sprung).
    float time_scale() const { return jump_.time_scale(); }
    int special_mode() const { return jump_.mode(); }
    // camera+0x280 (0x48bcb0): hood and bumper view name the own car, and the world pass 0x571050 and the road
    // reflection 0x570db0 then leave it out. Chase views and the jump and crash camera show it.
    bool inside_car() const { return !jump_.active() && !drag_shown_ && !mover_.chase(); }
    // Das gezeichnete Bild zeigt das Auto nicht (Dächer und Requisiten ohne Kollision, #3993): Sonderkamera aus und
    // Verfolgeransicht noch für dieses Bild, damit es neu gezeichnet werden kann.
    void drop_jump();
    // The cameras of the drag track (scene/drag_camera), an option. nullopt: the normal camera all the way.
    void set_drag_camera(std::optional<DragCamera> camera);
    bool drag_camera_shown() const { return drag_shown_; }
    const CameraView& camera_view() const { return view_; }
    const CubicCameraMover& mover() const { return mover_; }
    const ImpactShake& shake() const { return shake_; }
    const JumpCamera& jump() const { return jump_; }

private:
    CubicCameraMover mover_;
    ImpactShake shake_;
    JumpCamera jump_;
    const GroundSource* ground_ = nullptr;
    const TrackCollision* collision_ = nullptr;
    RoadAhead road_;
    bool noise_ = false;
    double clock_ = 0;  // game time, s

    std::array<int, 4> slots_ = {0, 1, 2, 4};  // 0x758928
    int slot_ = 0;                             // 0x758938
    bool fourth_slot_ = false;

    ChaseTarget last_;
    bool have_last_ = false;
    Vec3 last_velocity_;
    bool have_velocity_ = false;
    bool pending_cut_ = true;

    // Verfolger ab der jetzigen Ansicht neu anlegen (Übernahme aus der Sprungansicht).
    void take_over();
    CameraHandover handover() const;
    void start_over(ChaseTarget& car);
    void follow(const ChaseTarget& car, float dt);

    std::optional<DragCamera> drag_camera_;
    bool drag_shown_ = false;

    bool jump_shown_ = false;  // letztes update() zeigte die Sonderkamera
    bool jump_fresh_ = false;  // ... und erst seit diesem Bild: der Verfolger hat noch nichts verpasst
    float last_dt_ = 0;

    CameraView view_;
    Vec3 look_target_;
    Vec3 prev_eye_, prev_target_;
    bool have_prev_ = false;
    Vec3 eye_velocity_, target_velocity_;
};

}  // namespace nfsu
