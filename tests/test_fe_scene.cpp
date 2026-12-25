// Hintergrundszene des Frontends (scene/fe_scene.h): Kamera und Bewegung als Rechnung, Szene offscreen gezeichnet.
#include "platform/os.h"

#include <cmath>
#include <cstring>
#include <string>
#include <vector>

#include "check.h"
#include "core/background.h"
#include "core/hash.h"
#include "gfx/car_environment.h"
#include "gfx/com_ptr.h"
#include "gfx/device.h"
#include "platform/window.h"
#include "scene/fe_scene.h"

using namespace nfsu;
using nfsu::test::check;

namespace {
bool close3(Vec3 a, Vec3 b, float eps = 0.01f) {
    return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

bool read_surface(IDirect3DDevice9* d, IDirect3DSurface9* surface, std::vector<uint32_t>& out) {
    D3DSURFACE_DESC desc;
    surface->GetDesc(&desc);
    ComPtr<IDirect3DSurface9> copy;
    if (FAILED(d->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                              nullptr)) ||
        FAILED(d->GetRenderTargetData(surface, copy.get())))
        return false;
    D3DLOCKED_RECT lr;
    if (FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY))) return false;
    out.resize(size_t(desc.Width) * desc.Height);
    for (UINT y = 0; y < desc.Height; ++y)
        std::memcpy(&out[size_t(y) * desc.Width], static_cast<const uint8_t*>(lr.pBits) + size_t(y) * lr.Pitch,
                    desc.Width * 4);
    copy->UnlockRect();
    return true;
}
bool read_back(IDirect3DDevice9* d, std::vector<uint32_t>& out) {
    ComPtr<IDirect3DSurface9> back;
    return SUCCEEDED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put())) && read_surface(d, back.get(), out);
}
}  // namespace

NFSU_TEST(fe_scene_camera_and_motion) {
    // Werte aus der Spezifikation (Standard: Augenhöhe 1,06 m, 6,05 m Abstand; Preset 0 schräg vorn links, tief).
    check(close3(fe_camera_eye(FeCameraParams::orbit()), {-5.395f, 2.516f, 1.063f}),
          "Orbit 93/115/6: Auge (-5,40, 2,52, 1,06)");
    check(close3(fe_camera_eye(FeCameraParams::preset0()), {2.743f, 1.858f, 0.765f}),
          "Preset 0: Auge (2,74, 1,86, 0,77)");
    check(std::fabs(fe_camera_transition_seconds(FeCameraParams::orbit(), FeCameraParams::orbit()) - 0.3f) < 1e-6f,
          "Übergang mindestens 0,3 s");
    const float t = fe_camera_transition_seconds(FeCameraParams::preset0(), FeCameraParams::orbit());
    check(std::fabs(t - (5.761f + 108.068f + 2 * 23.466f) * 0.0055f) < 0.01f, "Übergang Preset 0 -> Orbit nach Formel");
    const FeCameraParams half = FeCameraParams::blend(FeCameraParams::preset0(), FeCameraParams::orbit(), 0.5f);
    check(std::fabs(half.yaw - 169.03f) < 0.05f, "Gier mischt über den kürzeren Weg (223 -> 115)");

    FeRoadMotion m;
    for (int i = 0; i < 60; ++i) m.update(1.0f / 60, 50);
    check(std::fabs(m.speed_kmh - 10) < 0.01f, "Annäherung 10 km/h je Sekunde");
    for (int i = 0; i < 600; ++i) m.update(1.0f / 60, 50);
    check(std::fabs(m.speed_kmh - 50) < 0.01f, "Ziel 50 km/h erreicht");
    check(m.position >= 0 && m.position < 200, "Straßenweg bleibt in der 200-m-Schleife");
    const float pend = std::fabs(m.shown_kmh() - m.speed_kmh);
    check(pend <= 5.0f, "Pendeln höchstens 5 km/h");
    FeRoadMotion slow;
    for (int i = 0; i < 60; ++i) slow.update(1.0f / 60, 1);
    check(slow.shown_kmh() == slow.speed_kmh, "unter 5 km/h kein Pendeln");
}

// Szene offscreen: Tunnel und Straße im Bild, die Straße bewegt sich.
NFSU_TEST(fe_scene_idle_orbit) {
    const FeCameraParams base = FeCameraParams::orbit();
    FeIdleOrbit o;
    for (int i = 0; i < 29 * 60; ++i) o.update(1.0f / 60, base);
    check(!o.active() && o.yaw == 0 && o.elevation == 0, "unter 30 s ohne Eingabe bleibt die Kamera stehen");
    for (int i = 0; i < 60 + 60; ++i) o.update(1.0f / 60, base);  // 2 s über der Schwelle
    check(o.active() && std::fabs(o.yaw - 9.0f) < 0.2f, "nach 30 s dreht die Gier mit 9 Grad/s (nach 1 s: 9 Grad)");
    float peak = 0;
    for (int i = 0; i < 29 * 60; ++i) {
        const float before = o.elevation;
        o.update(1.0f / 60, base);
        peak = std::fmax(peak, std::fabs(o.elevation - before) * 60);
    }
    check(peak <= 1.51f && peak > 1.4f, "Elevation höchstens 1,5 Grad/s, in der Periode erreicht");
    check(base.elevation + o.elevation >= 85 && base.elevation + o.elevation <= 140, "Elevation in 85..140");
    FeIdleOrbit up;  // an der Obergrenze bleibt sie dort
    FeCameraParams high = base;
    high.elevation = 139.9f;
    for (int i = 0; i < 70 * 60; ++i) up.update(1.0f / 60, high);
    check(high.elevation + up.elevation <= 140.0f + 1e-3f, "Elevation an der Obergrenze begrenzt");
    o.reset();
    check(!o.active() && o.yaw == 0 && o.elevation == 0, "Eingabe setzt zurück");
}

NFSU_TEST_DATA(fe_scene_render) {
    set_background_mode();
    Window w("nfsu test fe scene", 640, 480, false);
    Device d(w.handle(), w.width(), w.height());
    FrontEndScene scene(d.get(), game_dir);
    // Keine Fläche mit der weißen Ersatztextur (waren die beigen Vierecke an der Decke).
    int untextured = 0;
    for (uint32_t h : scene.used_textures()) untextured += !scene.textures().contains(h);
    check(!scene.used_textures().empty() && untextured == 0,
          "jede Textur der Szene gefunden (fehlen " + std::to_string(untextured) + ")");
    // Lichtschein aus GLOBALB.BUN und die Textur, die es nirgends gibt (wie DEFAULTALPHA), beide additiv.
    for (uint32_t h : {string_hash("HEADLIGHTGLOW"), 0xc2456b43u}) {
        const TextureMaterial* m = scene.materials().find(h);
        check(m && m->blend == TextureBlend::Additive, "Textur wird additiv gemischt: " + std::to_string(h));
    }
    const FeCameraParams cam = FeCameraParams::orbit();
    const Mat4 view = fe_camera_view(cam);
    const Mat4 proj =
        Mat4::perspective(2 * std::atan(std::tan(cam.fov * 3.14159265f / 360) * 0.75f), 4.0f / 3, 0.1f, 1000);
    auto shot = [&](std::vector<uint32_t>& out) {
        if (!d.begin_frame(0xff000000)) return false;
        scene.draw(d.get(), view, proj);
        d.end_frame();
        return read_back(d.get(), out);
    };
    std::vector<uint32_t> a, b;
    check(shot(a), "Szene gezeichnet und gelesen");
    for (int i = 0; i < 120; ++i) scene.motion().update(1.0f / 60, 50);
    check(shot(b), "zweites Bild nach 2 s Fahrt");
    if (a.size() != 640 * 480 || b.size() != a.size()) return;
    auto lit = [&](const std::vector<uint32_t>& img, int y0, int y1) {
        int n = 0;
        for (int y = y0; y < y1; y += 8)
            for (int x = 0; x < 640; x += 8) n += (img[size_t(y) * 640 + x] & 0xffffff) != 0;
        return n;
    };
    check(lit(a, 0, 160) > 400, "oberes Drittel: Tunneldecke und Himmel im Bild");
    check(lit(a, 320, 480) > 400, "unteres Drittel: Straße im Bild");
    int changed = 0;
    for (size_t i = 0; i < a.size(); i += 7) changed += (a[i] != b[i]);
    check(changed > 2000, "nach 2 s Fahrt hat sich die Straße bewegt (" + std::to_string(changed) + " Proben anders)");
}

NFSU_TEST(fe_scene_car_swap) {
    FeCarSwap swap;
    swap.request(true);
    check(swap.state == FeCarSwap::State::Waiting && !swap.update(1.0f, false) && swap.x == 0,
          "the old car waits for the camera");
    int loads = 0;
    float peak = 0, leaving = 0;
    for (int i = 0; i < 400 && swap.state != FeCarSwap::State::Idle; ++i) {
        const bool load = swap.update(1.0f / 60, true);
        loads += load;
        peak = std::fmax(peak, swap.x);
        if (swap.state == FeCarSwap::State::Leaving) leaving += 1.0f / 60;
        if (load) check(std::fabs(swap.x + 15.0f) < 0.01f, "the new car starts 15 m behind");
    }
    check(loads == 1 && swap.state == FeCarSwap::State::Idle && swap.x == 0, "one load, the new car ends at 0");
    check(leaving > 1.4f && leaving < 1.6f && peak > 24.0f && peak <= 25.01f, "25 m in 1.5 s");
    check(std::fabs(swap.travel - 40.0f) < 0.5f, "wheels covered 25 m out and 15 m in");
    FeCarSwap first;
    first.request(false);
    check(first.state == FeCarSwap::State::Entering && std::fabs(first.x + 15.0f) < 0.01f,
          "without a car it drives straight in");
    for (int i = 0; i < 45; ++i) first.update(1.0f / 60, true);
    // x(0.75 s) = -(sin(247.5 deg) + 1) * 3.414 * 15
    check(std::fabs(first.x + 3.9f) < 0.3f, "drive in eases out: " + std::to_string(first.x));
}

NFSU_TEST_DATA(fe_scene_stage_two) {
    set_background_mode();
    Window w("nfsu test fe scene 2", 640, 480, false);
    Device d(w.handle(), w.width(), w.height());
    FrontEndScene scene(d.get(), game_dir);
    check(scene.wet_road(), "the road mesh uses worldreflect");
    check(scene.lamps().size() >= 20, "four ceiling lamps per segment: " + std::to_string(scene.lamps().size()));
    const FeCameraParams cam = FeCameraParams::orbit();
    const Mat4 view = fe_camera_view(cam);
    const Mat4 proj =
        Mat4::perspective(2 * std::atan(std::tan(cam.fov * 3.14159265f / 360) * 0.75f), 4.0f / 3, 0.1f, 1000);
    auto shot = [&](std::vector<uint32_t>& out, bool reflect, bool flares) {
        scene.release_device_objects();  // drops the mirror image of the frame before
        if (!d.begin_frame(0xff000000)) return false;
        if (reflect) scene.draw_reflection(d.get(), view, proj, {});
        scene.draw(d.get(), view, proj);
        if (flares) scene.draw_flares(d.get(), view, proj, 640, {});
        d.end_frame();
        return read_back(d.get(), out);
    };
    std::vector<uint32_t> dry, wet, lit;
    check(shot(dry, false, false) && shot(wet, true, false) && shot(lit, true, true), "three pictures");
    if (dry.size() != 640 * 480 || wet.size() != dry.size() || lit.size() != dry.size()) return;
    auto brighter = [&](const std::vector<uint32_t>& a, const std::vector<uint32_t>& b, int y0, int y1) {
        int n = 0;
        for (size_t i = size_t(y0) * 640; i < size_t(y1) * 640; ++i)
            n += int((b[i] >> 8) & 0xff) > int((a[i] >> 8) & 0xff) + 8;
        return n;
    };
    const int road = brighter(dry, wet, 200, 480), sky = brighter(dry, wet, 0, 180);
    check(road > 2000 && sky == 0, "the mirror image shows on the road only: " + std::to_string(road));
    // A tail light behind the car shows from the orbit camera.
    fx::FlareLight tail;
    tail.position = {-2, 0.5f, 0.7f};
    tail.direction = {-1, 0, 0};
    tail.type = 1;
    tail.intensity = 0.7f;
    std::vector<uint32_t> with_tail;
    d.begin_frame(0xff000000);
    scene.draw(d.get(), view, proj);
    scene.draw_flares(d.get(), view, proj, 640, {tail});
    d.end_frame();
    std::vector<uint32_t> without_tail;
    check(read_back(d.get(), with_tail) && shot(without_tail, false, true), "tail light pictures");
    int red = 0;
    for (size_t i = 0; i < with_tail.size() && i < without_tail.size(); ++i)
        red += int((with_tail[i] >> 16) & 0xff) > int((without_tail[i] >> 16) & 0xff) + 8;
    check(red > 100, "the tail light glows red: " + std::to_string(red));
    // The ceiling lamps: look up at one ahead (from the standard camera the ceiling hides most of them).
    fx::FlareLight ahead;
    ahead.position = {1000, 0, 0};
    for (const fx::FlareLight& l : scene.lamps())
        if (l.position.x > 15 && l.position.x < ahead.position.x) ahead = l;
    const Mat4 up = Mat4::look_at(ahead.position + Vec3{-5, 0, -5}, ahead.position, {0, 0, 1});
    std::vector<uint32_t> dark, glowing;
    d.begin_frame(0xff000000);
    scene.draw(d.get(), up, proj);
    d.end_frame();
    check(read_back(d.get(), dark), "picture of the ceiling");
    d.begin_frame(0xff000000);
    scene.draw(d.get(), up, proj);
    scene.draw_flares(d.get(), up, proj, 640, {});
    d.end_frame();
    check(read_back(d.get(), glowing), "picture of the ceiling with flares");
    const int glow = brighter(dark, glowing, 0, 480);
    check(glow > 200, "the ceiling lamps glow: " + std::to_string(glow));
    // Environment faces: the road variant _Y must reach the cube map.
    CarEnvironment env(d.get());
    int faces = 0;
    env.render(
        d.get(), {0, 0, 1}, view,
        [&](const Mat4& v, const Mat4& p, int) {
            scene.draw_environment(d.get(), v, p, float(CarEnvironment::kEdge));
            ++faces;
        },
        0xff000000);
    int textured = 0;
    for (int f = 0; f < 6; ++f) {
        ComPtr<IDirect3DSurface9> face, copy;
        if (FAILED(env.texture()->GetCubeMapSurface(D3DCUBEMAP_FACES(f), 0, face.put()))) continue;
        std::vector<uint32_t> pixels;
        if (read_surface(d.get(), face.get(), pixels))
            for (uint32_t p : pixels) textured += (p & 0xffffff) != 0;
    }
    check(faces == 6 && textured > 500, "environment map has the tunnel: " + std::to_string(textured));
}
