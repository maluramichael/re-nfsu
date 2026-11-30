// nfsu.exe: eigenständige Engine für Need for Speed Underground.
// Liegt im Spielverzeichnis (statt Speed.exe) oder bekommt es per -data <pfad>.
//   nfsu.exe [-data <spielverzeichnis>] [-mode track|car] [-track 1001] [-car RX7] [-quit <sekunden>]
//            [-shot <datei.bmp> [-shot-at <sekunden>]]   Bild speichern und beenden (für Tests ohne Bildschirmfoto)
// track: Stadt aus Tracks/STREAML1RA.BUN, freie Kamera am Start der Route (W/A/S/D, Q/E, Pfeile, Umschalt).
// car:   ein Auto zum Ansehen, Kamera kreist (Pfeile drehen und zoomen).
#include <windows.h>

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <memory>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/solid.h"
#include "assets/texture_pack.h"
#include "assets/track.h"
#include "core/file.h"
#include "core/log.h"
#include "core/math.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "platform/window.h"
#include "scene/city.h"
#include "scene/free_camera.h"

using namespace nfsu;

namespace {

struct Options {
    std::string data_dir;
    std::string mode = "track";
    std::string track = "1001";
    std::string car = "RX7";
    double quit_after = 0;  // 0 = nie
    std::string shot_path;
    double shot_at = 5;
};

Options parse_options() {
    Options o;
    o.data_dir = exe_directory();
    for (int i = 1; i + 1 < __argc; ++i) {
        const std::string a = __argv[i];
        if (a == "-data") o.data_dir = __argv[++i];
        else if (a == "-mode") o.mode = __argv[++i];
        else if (a == "-track") o.track = __argv[++i];
        else if (a == "-car") o.car = __argv[++i];
        else if (a == "-quit") o.quit_after = std::atof(__argv[++i]);
        else if (a == "-shot") o.shot_path = __argv[++i];
        else if (a == "-shot-at") o.shot_at = std::atof(__argv[++i]);
    }
    return o;
}

bool starts_with(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
bool ends_with(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

// Serienauto: Grundteil und alle Teile von KIT00 in höchster Detailstufe A, ohne Räder.
bool is_stock_part(const std::string& car, const std::string& name) {
    if (name == car + "_BASE_A") return true;
    return starts_with(name, car + "_KIT00_") && ends_with(name, "_A") && name.find("WHEEL") == std::string::npos;
}

class Clock {
public:
    Clock() {
        QueryPerformanceFrequency(&freq_);
        QueryPerformanceCounter(&start_);
    }
    double seconds() const {
        LARGE_INTEGER now;
        QueryPerformanceCounter(&now);
        return double(now.QuadPart - start_.QuadPart) / double(freq_.QuadPart);
    }

private:
    LARGE_INTEGER freq_, start_;
};

void set_camera(IDirect3DDevice9* d3d, const Device& device, const Mat4& view, float far_plane) {
    const Mat4 proj = Mat4::perspective(0.9f, float(device.width()) / float(device.height()), 0.5f, far_plane);
    d3d->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
    d3d->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&proj));
}

int run() {
    const Options opt = parse_options();
    log_open(path_join(exe_directory(), "nfsu.log"));
    log_line("nfsu: Spielverzeichnis %s, Modus %s", opt.data_dir.c_str(), opt.mode.c_str());

    Window window("Need for Speed Underground (nfsu)", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    IDirect3DDevice9* d3d = device.get();
    TextureCache textures(d3d);

    // Auto (beide Modi): Serienteile in der Fahrzeugmitte.
    const std::string car_dir = path_join(path_join(opt.data_dir, "Cars"), opt.car);
    textures.add_all(load_texture_packs(ChunkFile::load(path_join(car_dir, "TEXTURES.BIN"))));
    std::vector<std::unique_ptr<Model>> car;
    for (const Solid& s : load_solids(ChunkFile::load(path_join(car_dir, "GEOMETRY.BIN"))))
        if (is_stock_part(opt.car, s.name)) car.push_back(std::make_unique<Model>(d3d, s));

    std::unique_ptr<City> city;
    FreeCamera camera;
    Mat4 car_world = Mat4::identity();
    if (opt.mode == "track") {
        const std::string tracks = path_join(opt.data_dir, "Tracks");
        city = std::make_unique<City>(d3d, textures, path_join(tracks, "STREAML1RA.BUN"));
        const std::vector<Vec3> route = load_track_path(ChunkFile::load(path_join(tracks, "TRACKB" + opt.track + ".lzc")));
        if (route.size() >= 2) {
            Vec3 start = route[0];
            start.z = city->height_near(start);
            car_world.m[3][0] = start.x;
            car_world.m[3][1] = start.y;
            car_world.m[3][2] = start.z;
            const Vec3 dir = normalize(route[1] - route[0]);
            camera.position = start - dir * 12.0f + Vec3{0, 0, 4.0f};
            camera.look_at(start);
        }
    }

    Clock clock;
    float orbit_yaw = 0.6f, orbit_distance = 7.0f;
    double last = clock.seconds();
    while (window.pump_messages()) {
        const double now = clock.seconds();
        const float dt = static_cast<float>(now - last);
        last = now;
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        if (window.take_resized()) device.resize(window.width(), window.height());

        if (!device.begin_frame(D3DCOLOR_XRGB(30, 34, 44))) {
            Sleep(50);
            continue;
        }
        setup_fixed_function(d3d);
        if (city) {
            camera.update(window, dt);
            set_camera(d3d, device, camera.view(), 1500.0f);
            city->draw(d3d, textures, camera.position, 600.0f);
        } else {
            orbit_yaw += dt * (0.4f + (window.key_down(VK_RIGHT) ? 1.5f : 0) - (window.key_down(VK_LEFT) ? 1.9f : 0));
            if (window.key_down(VK_UP)) orbit_distance = (std::max)(3.0f, orbit_distance - dt * 4);
            if (window.key_down(VK_DOWN)) orbit_distance = (std::min)(30.0f, orbit_distance + dt * 4);
            // Spielwelt ist Z-oben (Caliko06 track.md: Kollision x/y eben, z Höhe).
            const Vec3 eye = {std::cos(orbit_yaw) * orbit_distance, std::sin(orbit_yaw) * orbit_distance,
                              orbit_distance * 0.3f};
            set_camera(d3d, device, Mat4::look_at(eye, {0, 0, 0.5f}, {0, 0, 1}), 500.0f);
        }
        for (const auto& m : car) m->draw(d3d, textures, car_world);
        device.end_frame();
        if (!opt.shot_path.empty() && now >= opt.shot_at) {
            log_line("Bild %s: %s", opt.shot_path.c_str(), device.save_screenshot(opt.shot_path) ? "gespeichert" : "FEHLER");
            break;
        }
    }
    log_line("nfsu: beendet");
    return 0;
}

}  // namespace

int WINAPI WinMain(HINSTANCE, HINSTANCE, LPSTR, int) {
    try {
        return run();
    } catch (const std::exception& e) {
        log_line("Fehler: %s", e.what());
        MessageBoxA(nullptr, e.what(), "nfsu", MB_ICONERROR | MB_OK);
        return 1;
    }
}
