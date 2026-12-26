// Sparks and light trails: a wall scrape in a fixed race on track 1001 (0x465830, surface table 0x6ef2d0) and the
// fading light trail target (0x409b70).
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "assets/chunk.h"
#include "check.h"
#include "core/file.h"
#include "fx/car_effects.h"
#include "fx/particle_defs.h"
#include "fx/particle_system.h"
#include "fx/post_process.h"
#include "game/race_simulation.h"
#if NFSU_D3D9
#include "gfx/com_ptr.h"
#endif
#include "gfx/device.h"
#include "platform/window.h"

using namespace nfsu;
using nfsu::test::check;

namespace {

size_t sparks_of(fx::ParticleSystem& system, const std::string& group) {
    size_t n = 0;
    for (const fx::ParticleBatch& b : system.build({1, 0, 0}, {0, 0, 1}))
        if (b.def->group == group) n += b.vertices.size() / 4;
    return n;
}

BodyContact contact_of(float impulse, float sliding) {
    BodyContact c;
    c.impulse = impulse;
    c.sliding = sliding;
    return c;
}

// Particles of one contact against a wall after a short while (age 0 is invisible, 0x40464f).
size_t wall_sparks(const std::vector<fx::ParticleEmitterDef>& defs, const BodyContact& c) {
    fx::ParticleSystem system;
    system.set_viewers({c.point});
    fx::CarEffects effects(defs, system);
    effects.contact(c);
    return system.particle_count();
}

// Pixel of the back buffer as 0x00rrggbb.
uint32_t pixel_at(GfxDevice* d, int x, int y) {
#if NFSU_D3D9
    ComPtr<IDirect3DSurface9> back, copy;
    if (FAILED(d->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, back.put()))) return 0;
    D3DSURFACE_DESC desc;
    back->GetDesc(&desc);
    if (FAILED(d->CreateOffscreenPlainSurface(desc.Width, desc.Height, desc.Format, D3DPOOL_SYSTEMMEM, copy.put(),
                                              nullptr)) ||
        FAILED(d->GetRenderTargetData(back.get(), copy.get())))
        return 0;
    D3DLOCKED_RECT lr;
    if (FAILED(copy->LockRect(&lr, nullptr, D3DLOCK_READONLY))) return 0;
    uint32_t value = 0;
    std::memcpy(&value, static_cast<const uint8_t*>(lr.pBits) + y * lr.Pitch + x * 4, 4);
    copy->UnlockRect();
    return value & 0xffffffu;
#else
    std::vector<uint8_t> bgra;
    if (!d->read_back_buffer(bgra)) return 0;
    const int w = d->width(), h = d->height();
    if (x < 0 || y < 0 || x >= w || y >= h || bgra.size() != size_t(w) * size_t(h) * 4) return 0;
    uint32_t value = 0;
    std::memcpy(&value, bgra.data() + (size_t(y) * size_t(w) + size_t(x)) * 4, 4);
    return value & 0xffffffu;
#endif
}

bool near_colour(uint32_t c, int r, int g, int b) {
    return std::abs(int(c >> 16 & 0xff) - r) <= 2 && std::abs(int(c >> 8 & 0xff) - g) <= 2 &&
           std::abs(int(c & 0xff) - b) <= 2;
}

}  // namespace

NFSU_TEST_DATA(sparks_surface_thresholds) {
    const auto defs = fx::load_particle_defs(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    check(wall_sparks(defs, contact_of(9, 14)) == 0, "impulse 9 and sliding 14 m/s: below both rows, no sparks");
    check(wall_sparks(defs, contact_of(0, 30)) > 0, "sliding 30 m/s: scrape sparks (row 6, 15..50)");
    check(wall_sparks(defs, contact_of(14, 0)) > 0, "impulse 14: impact sparks (row 5, 10..15)");
    BodyContact car = contact_of(0, 30);
    car.with_car = true;
    check(wall_sparks(defs, car) == 0, "car against car does not scrape sparks (CAR row 6 has no group)");
}

// Full throttle out of the start of 1001, then a gentle steer into the wall: the car scrapes along it, sparks come out
// of the contacts, the wall sound is flagged, and the car is as able to drive as before.
NFSU_TEST_DATA(sparks_wall_scrape) {
    const auto defs = fx::load_particle_defs(ChunkFile::load(path_join(game_dir, "Global/GLOBALB.BUN")));
    RaceSetup setup;
    setup.track_id = 1001;
    setup.laps = 1;
    RaceSimulation sim(game_dir, setup);

    fx::ParticleSystem system;
    fx::CarEffects effects(defs, system);
    size_t contacts = 0, scraping = 0, most_sparks = 0;
    bool heard = false;
    float fastest_scrape = 0;
    const float dt = RaceSimulation::kStep;
    float racing = 0;
    for (int step = 0; step < 60 * 30 && racing < 9.0f; ++step) {
        VehicleControls c;
        c.throttle = 1;
        c.steer = racing > 3.0f ? 0.2f : 0.0f;
        sim.set_player_controls(c);
        sim.update(dt);
        if (sim.race().state() == RaceState::Running) racing += dt;
        heard = heard || sim.take_player_wall().touched;
        system.update(dt);
        for (const BodyContact& hit : sim.take_body_contacts()) {
            ++contacts;
            scraping += hit.sliding > 15.0f ? 1 : 0;
            fastest_scrape = std::max(fastest_scrape, hit.sliding);
            system.set_viewers({hit.point});
            effects.contact(hit);
        }
        most_sparks = std::max(most_sparks, sparks_of(system, "XECS_SOLID_WALL"));
    }
    std::printf("     %u contacts, %u above 15 m/s (fastest %.1f), %u sparks at most, %.0f km/h at the end\n",
                unsigned(contacts), unsigned(scraping), fastest_scrape, unsigned(most_sparks),
                sim.racer(0).vehicle->speed() * 3.6f);
    check(contacts > 0, "the car touched the wall");
    check(scraping > 0, "it scraped along the wall faster than 15 m/s");
    check(most_sparks > 0, "particles of XECS_SOLID_WALL");
    check(heard, "wall contact reported to the sound");
    // No damage model: after the scrape the car still has all wheels and drives.
    check(sim.racer(0).vehicle->wheels_on_ground() == 4 && sim.racer(0).vehicle->speed() > 5.0f,
          "after the scrape the car keeps driving");
}

// 0x409b70: what is drawn into the trail target stays and fades by 0x8296b4 per step of 1/60 s.
NFSU_TEST(light_trails_fade) {
    const Window window{"nfsu light_trails", 64, 64};
    // NOLINTNEXTLINE(misc-const-correctness): begin_frame is const in the D3D9 device only
    Device device{window.handle(), window.width(), window.height()};
    GfxDevice* d = device.get();
    fx::PostProcess post(d);
    enum class Lamp { Off, On };
    auto frame = [&](float dt, Lamp lamp_state) {
#if NFSU_D3D9
        d->BeginScene();
#else
        if (!device.begin_frame(0xff000000u)) return 0u;
#endif
        check(post.begin_scene_target(0xff000000u), "scene target");
        post.fade_light_streaks(dt);
        post.draw_into_streaks([&] {
            if (lamp_state != Lamp::On) return;
#if NFSU_D3D9
            const D3DRECT lamp{8, 8, 24, 24};
            d->Clear(1, &lamp, D3DCLEAR_TARGET, 0xffffffffu, 1.0f, 0);
#else
            const render::StateSnapshot saved = d->save_state();
            d->set_scissor_enabled(true);
            d->set_scissor(8, 8, 16, 16);
            d->clear(render::ClearPlanes::Color, 0xffffffffu);
            d->restore_state(saved);
#endif
        });
        post.add_light_streaks();
        post.apply_post();
#if NFSU_D3D9
        d->EndScene();
#else
        device.end_frame();
#endif
        return pixel_at(d, 16, 16);
    };
    const float step = 1.0f / 60;
    check(near_colour(frame(step, Lamp::On), 255, 255, 255), "the lamp is there");
    check(near_colour(frame(step, Lamp::Off), 130, 150, 180), "one step later faded by 0x82, 0x96, 0xb4");
    check(near_colour(frame(0.001f, Lamp::On), 130, 150, 180), "a frame before the next step keeps the trail");
    check(near_colour(frame(step, Lamp::Off), 66, 88, 127), "second step");
    check(pixel_at(d, 48, 48) == 0, "nothing beside the lamp");
    post.reset_light_streaks();
    check(frame(0, Lamp::Off) == 0, "a thrown away frame leaves no trail");
    post.release();
}
