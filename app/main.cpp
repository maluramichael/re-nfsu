// nfsu.exe: eigenständige Engine für Need for Speed Underground.
// Liegt im Spielverzeichnis (statt Speed.exe) oder bekommt es per -data <pfad>.
// Meilenstein 1 (docs/xp-build.md): RX7 texturiert, Kamera kreist, Pfeiltasten drehen und zoomen.
//   nfsu.exe [-data <spielverzeichnis>] [-car <name>] [-quit <sekunden>]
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
#include "core/file.h"
#include "core/log.h"
#include "core/math.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "platform/window.h"

using namespace nfsu;

namespace {

struct Options {
    std::string data_dir;
    std::string car = "RX7";
    double quit_after = 0;  // 0 = nie
};

Options parse_options() {
    Options o;
    o.data_dir = exe_directory();
    for (int i = 1; i + 1 < __argc; ++i) {
        const std::string a = __argv[i];
        if (a == "-data") o.data_dir = __argv[++i];
        else if (a == "-car") o.car = __argv[++i];
        else if (a == "-quit") o.quit_after = std::atof(__argv[++i]);
    }
    return o;
}

bool starts_with(const std::string& s, const std::string& p) { return s.compare(0, p.size(), p) == 0; }
bool ends_with(const std::string& s, const std::string& p) {
    return s.size() >= p.size() && s.compare(s.size() - p.size(), p.size(), p) == 0;
}

// Serienauto: Grundteil und alle Teile von KIT00 in höchster Detailstufe A, ohne Räder
// (die brauchen die Radpositionen aus den Markern, Meilenstein 3).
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

int run() {
    const Options opt = parse_options();
    log_open(path_join(exe_directory(), "nfsu.log"));
    log_line("nfsu: Spielverzeichnis %s, Auto %s", opt.data_dir.c_str(), opt.car.c_str());

    Window window("Need for Speed Underground (nfsu)", 1024, 768);
    Device device(window.handle(), window.width(), window.height());
    IDirect3DDevice9* d3d = device.get();

    const std::string car_dir = path_join(path_join(opt.data_dir, "Cars"), opt.car);
    TextureCache textures(d3d);
    textures.add_all(load_texture_packs(ChunkFile::load(path_join(car_dir, "TEXTURES.BIN"))));
    log_line("%u Texturen geladen", static_cast<unsigned>(textures.size()));

    std::vector<std::unique_ptr<Model>> models;
    for (const Solid& s : load_solids(ChunkFile::load(path_join(car_dir, "GEOMETRY.BIN")))) {
        if (!is_stock_part(opt.car, s.name)) continue;
        models.push_back(std::make_unique<Model>(d3d, s));
        log_line("Teil %s: %u Vertices, %u Gruppen", s.name.c_str(), s.vertex_count,
                 static_cast<unsigned>(s.groups.size()));
    }

    Clock clock;
    float yaw = 0.6f, distance = 7.0f;
    double last = clock.seconds();
    while (window.pump_messages()) {
        const double now = clock.seconds();
        const float dt = static_cast<float>(now - last);
        last = now;
        if (opt.quit_after > 0 && now > opt.quit_after) break;
        if (window.take_resized()) device.resize(window.width(), window.height());

        yaw += dt * (0.4f + (window.key_down(VK_RIGHT) ? 1.5f : 0) - (window.key_down(VK_LEFT) ? 1.9f : 0));
        if (window.key_down(VK_UP)) distance = (std::max)(3.0f, distance - dt * 4);
        if (window.key_down(VK_DOWN)) distance = (std::min)(30.0f, distance + dt * 4);

        if (!device.begin_frame(D3DCOLOR_XRGB(30, 34, 44))) {
            Sleep(50);
            continue;
        }
        // Spielwelt ist Z-oben (Caliko06 track.md: Kollision x/y eben, z Höhe).
        const Vec3 eye = {std::cos(yaw) * distance, std::sin(yaw) * distance, distance * 0.3f};
        const Mat4 view = Mat4::look_at(eye, {0, 0, 0.5f}, {0, 0, 1});
        const Mat4 proj = Mat4::perspective(0.9f, float(device.width()) / float(device.height()), 0.1f, 500.0f);
        d3d->SetTransform(D3DTS_VIEW, reinterpret_cast<const D3DMATRIX*>(&view));
        d3d->SetTransform(D3DTS_PROJECTION, reinterpret_cast<const D3DMATRIX*>(&proj));
        setup_fixed_function(d3d);
        for (const auto& m : models) m->draw(d3d, textures, Mat4::identity());
        device.end_frame();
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
