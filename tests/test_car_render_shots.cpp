// Bilder der Auto-Darstellung für die Sichtprüfung: NFSU_CAR_RENDER_SHOTS=<ordner> setzen, sonst übersprungen.
// Garage (Frontend-Licht) ohne und mit Umgebungs-Cubemap, Strecke 1001 am Start mit Cubemap aus der Stadt, Räder
// mit Lenkung, Drehung und Einfederung.
#include <cmath>
#include <cstdlib>
#include <string>

#include "assets/chunk.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "gfx/car_environment.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "physics/track_collision.h"
#include "platform/window.h"
#include "scene/car_model.h"
#include "scene/city.h"
#include "scene/world_view.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

CarPose pose_at(Vec3 p, float heading, float ground) {
    CarPose pose;
    const float c = std::cos(heading), s = std::sin(heading);
    pose.body.m[0][0] = c;
    pose.body.m[0][1] = s;
    pose.body.m[1][0] = -s;
    pose.body.m[1][1] = c;
    pose.body.m[3][0] = p.x;
    pose.body.m[3][1] = p.y;
    pose.body.m[3][2] = p.z + ground;
    return pose;
}

CityView view_for(Vec3 eye, const Mat4& view, const Mat4& proj, float width) {
    CityView cv;
    cv.eye = eye;
    cv.forward = normalize(Vec3{view.m[0][2], view.m[1][2], view.m[2][2]});
    cv.view = view;
    cv.projection = proj;
    cv.viewport_width = width;
    cv.flags = player_view_flags(false);
    return cv;
}

}  // namespace

NFSU_TEST(car_render_screenshots) {
    const char* dir = std::getenv("NFSU_CAR_RENDER_SHOTS");
    if (!dir) return;
    const CarCatalog cat(game_dir);
    Window window("nfsu car_render", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    IDirect3DDevice9* d3d = device.get();
    TextureCache textures(d3d);
    cat.upload_textures(textures);
    const Mat4 proj = Mat4::perspective(0.8f, 1024.0f / 768.0f, 0.1f, 3000.0f);

    // Stadt der Strecke 1001 und Startpunkt wie TrackViewer (app/viewer_modes.cpp).
    City city(d3d, textures, game_dir, 1001);
    const ChunkFile trackb = ChunkFile::load(path_join(path_join(game_dir, "Tracks"), "TRACKB1001.lzc"));
    const TrackData data = load_track_data(trackb);
    const TrackCollision collision = TrackCollision::load(trackb);
    Vec3 start = {data.nodes[0].x, data.nodes[0].y, 0};
    if (!collision.ground_height_at(start.x, start.y, start.z)) start.z = city.height_near(start);
    const Vec3 along = normalize(Vec3{data.nodes[1].x - start.x, data.nodes[1].y - start.y, 0});
    const float heading = std::atan2(along.y, along.x);

    CarEnvironment env(d3d);
    auto render_env = [&](Vec3 eye, const Mat4& view) {
        env.render(
            d3d, eye, view,
            [&](const Mat4& v, const Mat4& p, int) {
                setup_fixed_function(d3d);
                city.draw(d3d, textures, view_for(eye, v, p, float(CarEnvironment::kEdge)));
            },
            D3DCOLOR_XRGB(0, 0, 0));
    };

    struct Shot {
        const char* car;
        const char* paint;
        float yaw;
    };
    const Shot shots[] = {
        {"RX7", "GLOSS_L1_COLOR05", 0.7f}, {"SKYLINE", "GLOSS_L1_COLOR03", 2.5f}, {"GOLF", "METAL_L2_COLOR01", -0.8f}};
    for (const Shot& s : shots) {
        CarOptions opt;
        opt.paint = s.paint;
        const CarModel car(d3d, textures, assemble_car(cat, s.car, opt));
        // Garage: Frontend-Licht, Auto im Ursprung, Kamera wie CarViewer. Ohne Cubemap = Grafikstufe 0 (exakt),
        // mit Cubemap aus der Stadt am Start der Strecke 1001 als Umgebung (die Garage des Spiels ist nicht
        // nachgebaut).
        for (int with_env = 0; with_env < 2; ++with_env) {
            const float dist = 5.5f;
            const Vec3 eye = {std::cos(s.yaw) * dist, std::sin(s.yaw) * dist, 1.6f};
            CarScene scene;
            scene.view = Mat4::look_at(eye, {0, 0, 0.3f}, {0, 0, 1});
            scene.projection = proj;
            scene.lighting = CarLightingScene::FrontEnd;
            const CarPose pose;
            for (int frame = 0; frame < 3; ++frame) {
                window.pump_messages();
                check(device.begin_frame(D3DCOLOR_XRGB(40, 44, 52)), std::string(s.car) + ": Bild begonnen");
                if (with_env) {
                    // Cubemap mit derselben Blickrichtung wie die Garagenkamera, Auge am Start der Strecke.
                    const Vec3 world_eye = start + eye + Vec3{0, 0, 1.0f};
                    render_env(world_eye, Mat4::look_at(world_eye, start + Vec3{0, 0, 1.3f}, {0, 0, 1}));
                    scene.environment = &env;
                }
                setup_fixed_function(d3d);
                car.draw(d3d, textures, scene, pose);
                device.end_frame();
            }
            const std::string path = std::string(dir) + "/garage_" + s.car + (with_env ? "_env" : "") + ".bmp";
            check(device.save_screenshot(path), "Bild " + path);
        }
        // Strecke: Kamera hinter dem Auto, Cubemap aus der Stadt, Rennlicht, Schatten.
        {
            const CarPose pose = pose_at(start, heading, car.ground_offset());
            const Vec3 car_pos = {pose.body.m[3][0], pose.body.m[3][1], pose.body.m[3][2]};
            const float a = heading + s.yaw * 0.5f;
            const Vec3 eye = car_pos - Vec3{std::cos(a), std::sin(a), 0} * 6.0f + Vec3{0, 0, 2.0f};
            CarScene scene;
            scene.view = Mat4::look_at(eye, car_pos + Vec3{0, 0, 0.5f}, {0, 0, 1});
            scene.projection = proj;
            scene.environment = &env;
            scene.ground = &collision;
            for (int frame = 0; frame < 3; ++frame) {
                window.pump_messages();
                check(device.begin_frame(D3DCOLOR_XRGB(0, 0, 0)), std::string(s.car) + ": Streckenbild begonnen");
                render_env(eye, scene.view);
                setup_fixed_function(d3d);
                city.draw(d3d, textures, view_for(eye, scene.view, proj, 1024));
                car.draw(d3d, textures, scene, pose);
                device.end_frame();
            }
            const std::string path = std::string(dir) + "/track_" + s.car + ".bmp";
            check(device.save_screenshot(path), "Bild " + path);
        }
    }
    // Räder in Bewegung: RX7 schräg von vorn, Lenkung -0.4 / 0 / 0.4 rad, Drehung und Einfederung je Bild.
    const CarModel car(d3d, textures, assemble_car(cat, "RX7"));
    for (int k = 0; k < 3; ++k) {
        CarScene scene;
        scene.view = Mat4::look_at({3.2f, 3.0f, 1.0f}, {1.0f, 0, 0.0f}, {0, 0, 1});
        scene.projection = proj;
        scene.lighting = CarLightingScene::FrontEnd;
        CarPose pose;
        for (int w = 0; w < 4; ++w) {
            pose.wheels[w].spin = 0.6f * float(k);
            pose.wheels[w].steer = w < 2 ? 0.4f * float(k - 1) : 0.0f;
            pose.wheels[w].compression = 0.03f * float(k);
        }
        for (int frame = 0; frame < 3; ++frame) {
            window.pump_messages();
            device.begin_frame(D3DCOLOR_XRGB(40, 44, 52));
            setup_fixed_function(d3d);
            car.draw(d3d, textures, scene, pose);
            device.end_frame();
        }
        const std::string path = std::string(dir) + "/wheels_" + std::to_string(k) + ".bmp";
        check(device.save_screenshot(path), "Bild " + path);
    }
}
