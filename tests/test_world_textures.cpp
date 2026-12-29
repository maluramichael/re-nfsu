// Texturen der Stadt je Strecke: was die geladenen Pakete nicht liefern, bleibt gezählt und unsichtbar
// (Karte 3492, docs/module-world_render.md "Fehlende Texturen").
//
// Die Obergrenzen sind an der Installation gemessen (Szeneriemodelle der geladenen Blöcke gegen GLOBALB, INGAMEB,
// TEX<id>TRACK.BIN und die Blöcke aus 0x34107). Die Driftstrecken 13xx haben absichtlich kleine Texturpakete
// (STREAML1RB_1301.BUN 200 Texturen gegen 402 bei 1201), und das Spiel lädt kein weiteres (0x4496a0).
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "assets/track.h"
#include "assets/track_data.h"
#include "check.h"
#include "core/file.h"
#include "gfx/device.h"
#include "gfx/model.h"
#include "gfx/texture_cache.h"
#include "platform/window.h"
#include "scene/city.h"
#include "scene/world_view.h"
#include "wait_for_frame.h"

using namespace nfsu;
using nfsu::test::begin_frame_when_ready;
using nfsu::test::check;

namespace {

size_t missing_limit(int track) {
    if (track == 1099) return 0;
    if (track < 1200) return 3;  // L1RA: Rundkurse und Sprints
    switch (track) {
        case 1201:
        case 1210:
            return 60;
        case 1206:
        case 1214:
            return 108;
        case 1202:
            return 2;
        case 1207:
            return 5;
        case 1301:
        case 1302:
        case 1303:
        case 1304:
            return 257;
        case 1305:
        case 1306:
        case 1307:
        case 1308:
            return 231;
        default:
            return 0;
    }
}

struct Survey {
    size_t frames = 0;
    size_t skipped = 0;
    size_t drawn = 0;
    size_t worst = 0;
    Vec3 worst_eye;
    int worst_yaw = 0;  // Grad wie -cam
};

// Kamera 2,5 m über jedem Punkt, Blick in vier Richtungen: wie viele Gruppen bleiben mangels Textur weg?
Survey survey(Window& window, Device& device, City& city, const TextureCache& textures,
              const std::vector<Vec3>& points) {
    Survey out;
    GfxDevice* d3d = device.get();
    for (Vec3 eye : points) {
        eye.z = city.height_near(eye) + 2.5f;
        for (int yaw = 0; yaw < 360; yaw += 90) {
            const float a = float(yaw) * 3.14159265f / 180.0f;
            const Vec3 target = eye + Vec3{std::cos(a), std::sin(a), 0};
            window.pump_messages();
            begin_frame_when_ready(window, device, City::clear_color());  // first: a lost device has no size
            CityView view;
            view.eye = eye;
            view.forward = normalize(target - eye);
            view.view = world_view_matrix(eye, target);
            view.projection = Mat4::perspective(0.9f, float(device.width()) / float(device.height()), 0.5f, 3000.0f);
            view.viewport_width = 1024.0f;  // Detailstufen wie im Standardfenster
            view.flags = player_view_flags(false);

            city.draw(d3d, textures, view);
            device.end_frame(false);  // ohne Present: gebraucht werden nur die Zähler

            const CityDrawStats& st = city.last_stats();
            ++out.frames;
            out.skipped += st.groups_without_texture;
            for (size_t n : st.groups_by_effect) out.drawn += n;
            if (st.groups_without_texture > out.worst) {
                out.worst = st.groups_without_texture;
                out.worst_eye = eye;
                out.worst_yaw = yaw;
            }
        }
    }
    return out;
}

// Bis zu 24 Routenknoten.
std::vector<Vec3> route_points(const std::vector<Vec3>& route) {
    std::vector<Vec3> out;
    for (size_t i = 0; i < route.size(); i += std::max<size_t>(1, route.size() / 24)) out.push_back(route[i]);
    return out;
}

// Mitte jedes Grenzpolygons: so weit, wie die Sichtlisten der Strecke reichen, auch abseits der Fahrbahn.
std::vector<Vec3> boundary_points(const TrackStream& stream) {
    std::vector<Vec3> out;
    for (const StreamBoundary& b : stream.boundaries) {
        Vec3 c = {0, 0, 0};
        const size_t n = b.xy.size() / 2;
        for (size_t i = 0; i < n; ++i) c = c + Vec3{b.xy[i * 2], b.xy[i * 2 + 1], 0};
        out.push_back(c * (1.0f / float(n)));
    }
    return out;
}

std::string describe(const Survey& s) {
    char buf[160];
    std::snprintf(buf, sizeof(buf), "%u Bilder, %u Gruppen gezeichnet, %u ausgelassen", unsigned(s.frames),
                  unsigned(s.drawn), unsigned(s.skipped));
    std::string out = buf;
    if (s.worst) {
        std::snprintf(buf, sizeof(buf), " (höchstens %u bei -cam %.0f,%.0f,%.1f,%d,0)", unsigned(s.worst),
                      s.worst_eye.x, s.worst_eye.y, s.worst_eye.z, s.worst_yaw);
        out += buf;
    }
    return out;
}

}  // namespace

NFSU_TEST_DATA(world_textures_all_tracks) {
    Window window("nfsu world_textures", 640, 480);
    Device device(window.handle(), window.width(), window.height());

    const std::vector<TrackInfo> tracks = load_track_infos(ChunkFile::load(path_join(game_dir, "Global/GlobalB.lzc")));
    size_t loaded = 0;
    for (const TrackInfo& t : tracks) {
        const std::string id = std::to_string(t.id);
        const std::string trackb = path_join(game_dir, "Tracks/TRACKB" + id + ".lzc");
        if (!file_exists(trackb)) continue;
        TextureCache textures(device.get());
        City city(device.get(), textures, game_dir, t.id);
        ++loaded;

        const std::vector<uint32_t>& missing = city.missing_textures();
        const Survey on_route =
            survey(window, device, city, textures, route_points(load_track_path(ChunkFile::load(trackb))));
        char line[160];
        std::snprintf(line, sizeof(line), "Strecke %d (%s): %u von %u Texturen fehlen (höchstens %u); Route: ", t.id,
                      t.region.c_str(), unsigned(missing.size()), unsigned(city.used_texture_count()),
                      unsigned(missing_limit(t.id)));
        // 1099 (Testgelände, 40 Texturen) ist die kleinste Strecke.
        check(missing.size() <= missing_limit(t.id) && city.used_texture_count() >= 40 && on_route.drawn > 0,
              line + describe(on_route));
        // Driftstrecken: das kleine Texturpaket enthält alles, was von der Fahrbahn aus zu sehen ist.
        if (t.id >= 1300) check(on_route.skipped == 0, "Strecke " + id + ": von der Route aus fehlt keine Gruppe");

        if (t.id == 1001) {
            // 0x828dcf0b (XO_POWERTOWER) und 0x74cfb820 (XB_WH_CARGOSHED1) hat keine Datei der Installation,
            // 0x2f93d9e1 (OBJ_CONTAINER_TOPS) nur STREAML1RE_1207.BUN, also die falsche Region.
            std::vector<uint32_t> got = missing;
            std::sort(got.begin(), got.end());
            check(got == std::vector<uint32_t>{0x2f93d9e1u, 0x74cfb820u, 0x828dcf0bu},
                  "Strecke 1001: genau die drei Lücken der Spieldaten");
        }
        if (t.id == 1301) {
            const Survey off_route = survey(window, device, city, textures, boundary_points(city.stream()));
            check(off_route.skipped > 0,
                  "Strecke 1301 abseits der Route: Gruppen ohne Textur ausgelassen statt weiß: " + describe(off_route));
        }
    }
    check(loaded == 31, "31 Strecken geprüft (" + std::to_string(loaded) + ")");
}
