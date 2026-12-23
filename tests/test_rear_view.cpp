// Rear view mirror (scene/rear_view.h): rules of 0x42e620, camera of 0x485300, and the picture on track 1001.
// NFSU_SHOT_DIR=<folder> saves it as rear_view.bmp.
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/track.h"
#include "check.h"
#include "core/background.h"
#include "core/file.h"
#ifdef _WIN32
#include "gfx/com_ptr.h"
#endif
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "physics/track_collision.h"
#include "platform/window.h"
#include "scene/camera_view.h"
#include "scene/car_model.h"
#include "scene/city.h"
#include "scene/rear_view.h"
#include "scene/world_view.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

constexpr uint32_t kBackground = 0xffff00ffu;

Mat4 car_at(Vec3 position, Vec3 forward) {
    const Vec3 f = normalize(forward), up = {0, 0, 1};
    const Vec3 left = normalize(cross(up, f));
    Mat4 m = Mat4::identity();
    const Vec3 rows[4] = {f, left, cross(f, left), position};
    for (int i = 0; i < 4; ++i) m.m[i][0] = rows[i].x, m.m[i][1] = rows[i].y, m.m[i][2] = rows[i].z;
    return m;
}

#ifdef _WIN32
bool read_back(IDirect3DDevice9* d, std::vector<uint32_t>& out, UINT width, UINT height) {
    ComPtr<IDirect3DSurface9> back, copy;
    if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put()))) return false;
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);
    if (desc.Width != width || desc.Height != height ||
        FAILED(d->CreateOffscreenPlainSurface(width, height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(), nullptr)) ||
        FAILED(d->GetRenderTargetData(back.get(), copy.get())))
        return false;
    D3DLOCKED_RECT lr;
    if (FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY))) return false;
    out.resize(size_t(width) * height);
    for (UINT y = 0; y < height; ++y)
        std::memcpy(&out[size_t(y) * width], static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch, width * 4);
    copy->UnlockRect();
    return true;
}
#else
bool read_back(GfxDevice* d, std::vector<uint32_t>& out, UINT width, UINT height) {
    std::vector<uint8_t> bgra;
    if (!d->read_back_buffer(bgra) || bgra.size() != size_t(width) * size_t(height) * 4) return false;
    out.resize(size_t(width) * height);
    std::memcpy(out.data(), bgra.data(), bgra.size());
    return true;
}
#endif

// Track 1001 from a route node, the player looking along the route, on a 640 x 480 picture.
struct Stage {
    Window window{"nfsu rear_view", 640, 480};
    Device device{window.handle(), window.width(), window.height()};
    TextureCache textures{device.get()};
    City city;
    CarCatalog catalog;
    std::unique_ptr<CarModel> car;
    RearViewMirror mirror;
    Mat4 player;
    TrackCollision ground;

    explicit Stage(const std::string& game)
        : city(device.get(), textures, game, 1001),
          catalog(game),
          ground(TrackCollision::load(ChunkFile::load(path_join(game, "Tracks/TRACKB1001.lzc")))) {
        catalog.upload_textures(textures);
        car = std::make_unique<CarModel>(device.get(), textures, assemble_car(catalog, "RX7"));
        const ChunkFile trackb = ChunkFile::load(path_join(game, "Tracks/TRACKB1001.lzc"));
        const std::vector<Vec3> route = load_track_path(trackb);
        Vec3 position = route[33], ahead = route[35];
        ground.ground_height_at(position.x, position.y, position.z);
        position.z += 0.3f;  // the car origin rides about this far above the road
        ahead.z = position.z;
        player = car_at(position, ahead - position);
    }

    // The mirror alone on a magenta screen. behind: an RX7 8 m behind and 2.5 m to the right of the player.
    std::vector<uint32_t> picture(bool behind) {
        GfxDevice* d3d = device.get();
        window.pump_messages();
        if (!device.begin_frame(kBackground)) return {};
#ifdef _WIN32
        setup_fixed_function(d3d);
#endif
        if (mirror.begin(d3d)) {
            CityView view;
            view.eye = rear_view_eye(player);
            view.view = rear_view_matrix(player);
            view.forward = {view.view.m[0][2], view.view.m[1][2], view.view.m[2][2]};
            view.projection = rear_view_projection();
            view.viewport_width = float(kRearViewWidth);
            view.flags = mirror_view_flags(false);
            view.sky = false;
            view.options.road_reflection = 0;
            view.options.headlights = 0;
            if (behind)
                view.draw_cars = [&](GfxDevice* d) {
                    CarScene scene;
                    scene.view = view.view;
                    scene.projection = view.projection;
                    const Vec3 forward = {player.m[0][0], player.m[0][1], player.m[0][2]};
                    const Vec3 left = {player.m[1][0], player.m[1][1], player.m[1][2]};
                    const Vec3 position = {player.m[3][0], player.m[3][1], player.m[3][2]};
                    CarPose pose;
                    Vec3 there = position - forward * 8.0f - left * 2.5f;
                    ground.ground_height_at(there.x, there.y, there.z);
                    there.z += 0.3f;
                    pose.body = car_at(there, forward);
                    car->draw(d, textures, scene, pose);
                };
            city.draw(d3d, textures, view);
            mirror.finish(d3d, textures);
        }
        mirror.composite(d3d, full_screen(640, 480));
#ifdef _WIN32
        d3d->EndScene();
#else
        device.end_frame();
#endif
        std::vector<uint32_t> out;
        if (!read_back(d3d, out, 640, 480)) out.clear();
        const char* dir = std::getenv("NFSU_SHOT_DIR");
        if (behind && dir && *dir) device.save_screenshot(path_join(dir, "rear_view.bmp"));
#ifdef _WIN32
        d3d->Present(nullptr, nullptr, nullptr, nullptr);
#endif
        return out;
    }
};

// What the composite put on the magenta screen; left / right: pixels the car behind changed in each half.
struct Counts {
    int outside = 0, inside = 0, lit = 0, blue = 0, left = 0, right = 0;
};

Counts count(const std::vector<uint32_t>& with_car, const std::vector<uint32_t>& empty) {
    Counts n;
    for (size_t i = 0; i < with_car.size(); ++i) {
        const int x = int(i % 640), y = int(i / 640);
        const uint32_t c = with_car[i];
        const int red = int(c >> 16 & 0xff), green = int(c >> 8 & 0xff), b = int(c & 0xff);
        const bool drawn = (c & 0xffffff) != 0xff00ff;
        const bool quad = x >= 200 && x < 440 && y >= 15 && y < 95;
        (quad ? n.inside : n.outside) += drawn;
        n.lit += drawn && red + green + b > 90;
        n.blue += drawn && b > 100 && b > red + 60 && red < 120;  // magenta is red, so it does not count
        if (c != empty[i]) (x < 320 ? n.left : n.right) += 1;
    }
    return n;
}

}  // namespace

NFSU_TEST(rear_view_rules_and_camera) {
    RearViewState s;
    s.pov = 2;
    check(rear_view_shown(s), "bumper camera with the option on");
    for (const int pov : {0, 1, 4}) {
        s.pov = pov;
        check(!rear_view_shown(s), "no mirror outside the car, view " + std::to_string(pov));
    }
    s.pov = 3;
    check(rear_view_shown(s), "view 3 is inside the car too");
    for (bool RearViewState::* const off : {&RearViewState::look_back, &RearViewState::special_camera,
                                            &RearViewState::drift, &RearViewState::race_over}) {
        RearViewState t = s;
        t.*off = true;
        check(!rear_view_shown(t), "look back, jump camera, drift and finish hide it");
    }
    s.option = false;
    check(!rear_view_shown(s), "the option turns it off");

    // A car heading +y: the eye is 0.5 m above it, things behind are in front of the mirror camera, and the car's
    // right side is on the camera's left (the flipped blit puts it on the right of the screen).
    const Mat4 car = car_at({10, 20, 5}, {0, 1, 0});
    const Vec3 eye = rear_view_eye(car);
    check(std::fabs(eye.x - 10) < 1e-4f && std::fabs(eye.y - 20) < 1e-4f && std::fabs(eye.z - 5.5f) < 1e-4f,
          "eye 0.5 m above the car origin");
    const Mat4 view = rear_view_matrix(car);
    const Vec3 right_behind = {12, 10, 5.5f};  // heading +y: right is +x
    const float x =
        right_behind.x * view.m[0][0] + right_behind.y * view.m[1][0] + right_behind.z * view.m[2][0] + view.m[3][0];
    const float z =
        right_behind.x * view.m[0][2] + right_behind.y * view.m[1][2] + right_behind.z * view.m[2][2] + view.m[3][2];
    check(std::fabs(x + 2) < 1e-3f && std::fabs(z - 10) < 1e-3f, "behind is ahead, right is left");

    const Mat4 p = rear_view_projection();
    const float half_x = std::atan(1.0f / p.m[0][0]) * 57.29578f, half_y = std::atan(1.0f / p.m[1][1]) * 57.29578f;
    check(std::fabs(half_x - 54.93f) < 0.02f && std::fabs(half_y - 13.73f) < 0.02f, "half angles of 0x40dd00, view 3");
    check(mirror_view_flags(false) == 0x1038 && mirror_view_flags(true) == 0x1034, "view flags of 0x53e290");
}

NFSU_TEST_DATA(rear_view_image) {
    set_background_mode();
    Stage stage(game_dir);
    const std::vector<uint32_t> empty = stage.picture(false), with_car = stage.picture(true);
    check(!empty.empty() && !with_car.empty(), "picture read back");
    if (empty.empty() || with_car.empty()) return;

    const Counts n = count(with_car, empty);
    check(n.outside == 0, "nothing outside (200, 15)..(440, 95): " + std::to_string(n.outside));
    check(n.inside > 240 * 80 / 3 && n.inside < 240 * 80 * 95 / 100,
          "the mask cuts the outline out of the quad: " + std::to_string(n.inside) + " of 19200");
    check(n.blue > 150, "the blue frame of RVM: " + std::to_string(n.blue) + " pixels");
    check(n.lit > 500, "the street behind shows: " + std::to_string(n.lit) + " lit pixels");
    check(n.right > 100 && n.right > 4 * n.left, "a car behind on the right shows in the right half: " +
                                                     std::to_string(n.left) + " / " + std::to_string(n.right));
}
