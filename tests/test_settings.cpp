// nfsu.ini und Kommandozeile (re-playbook HANDBUCH.md Abschnitt 10, 11 und 25): Reihenfolge Kommandozeile vor ini
// vor Vorgabe, Hintergrundläufe lesen die ini nicht, unbekannte Schlüssel bleiben beim Schreiben erhalten.
#include "platform/os.h"

#include <vector>

#include "../app/display.h"
#include "../app/options.h"
#include "check.h"
#include "config/settings.h"
#include "core/file.h"
#include "temp_folder.h"

namespace nfsu::test {

namespace {

nfsu::app::Options parse(std::vector<const char*> args) {
    args.insert(args.begin(), "nfsu.exe");
    return nfsu::app::parse_options(static_cast<int>(args.size()), const_cast<char**>(args.data()));
}

}  // namespace

NFSU_TEST(settings_ini) {
    Settings s;
    check(s.skip_intro, "Vorgabe: Intro-Filme überspringen");
    parse_settings("skip_intro = 0\n", s);
    check(!s.skip_intro, "ini skip_intro = 0 schaltet die Filme ein");
    parse_settings("skip_intro = 7 ; ungültig\n", s);
    check(!s.skip_intro, "ungültiger Wert ändert nichts");
    parse_settings("renderer = opengl\nrenderer = glide\nlook = enhanced\nlook = shiny\ngamma = console\ngamma = 2.2\n",
                   s);
    check(s.display.reflections == render::Reflections::Screen, "reflections grow with the screen by default");
    parse_settings("reflections = original\nreflections = huge\n", s);
    check(s.display.reflections == render::Reflections::Original, "reflections: an unknown name changes nothing");
    check(s.display.renderer == render::Backend::OpenGl, "renderer: an unknown name changes nothing");
    check(s.display.look == render::Look::Enhanced, "look: an unknown name changes nothing");
    check(s.display.gamma == render::Gamma::Console, "gamma: an unknown name changes nothing");

    const std::string text = format_settings(s, "# alt\nwindow = borderless\nmod_dir = mods\nskip_intro = 1\n");
    Settings back;
    parse_settings(text, back);
    check(back.display.renderer == render::Backend::OpenGl, "renderer is written and read again");
    check(back.display.look == render::Look::Enhanced, "look is written and read again");
    check(back.display.reflections == render::Reflections::Original, "reflections is written and read again");
    check(back.display.gamma == render::Gamma::Console, "gamma is written and read again");
    check(!back.skip_intro && back.display.mode == WindowMode::Windowed,
          "bekannte Werte kommen aus s, nicht aus der alten Datei");
    check(text.find("mod_dir = mods") != std::string::npos, "unbekannter Schlüssel bleibt erhalten");

    check(s.traffic, "Vorgabe: Verkehr wie im Original");
    parse_settings("traffic = off\n", s);
    check(!s.traffic, "ini traffic = off");
    parse_settings("traffic = 2\n", s);
    check(!s.traffic, "ungültiger Wert ändert nichts");
    check(format_settings(s).find("traffic = off") != std::string::npos, "traffic wird geschrieben");

    check(s.street_props == StreetPropsMode::Original, "street props fall as in the original by default");
    parse_settings("street_props = return\n", s);
    parse_settings("street_props = maybe\n", s);
    check(s.street_props == StreetPropsMode::ComeBack, "street_props = return, an unknown value changes nothing");
    check(s.start_scene, "the start scene is on by default");
    parse_settings("start_scene = 0\n", s);
    check(!s.start_scene && format_settings(s).find("start_scene = 0") != std::string::npos, "start_scene = 0");
    check(format_settings(s).find("street_props = return") != std::string::npos, "street_props is written");

    Settings v;
    check(v.display.vsync, "Vorgabe: VSync an");
    parse_settings("vsync = 0\n", v);
    check(!v.display.vsync, "ini vsync = 0 schaltet VSync aus");
    parse_settings("vsync = 7\n", v);
    check(!v.display.vsync, "ungültiger VSync-Wert ändert nichts");
    check(format_settings(v).find("vsync = 0") != std::string::npos, "vsync wird geschrieben");
    Settings vsync_back;
    parse_settings(format_settings(v), vsync_back);
    check(!vsync_back.display.vsync, "vsync kommt aus der ini zurück");
}

NFSU_TEST(render_backends_built) {
    const render::BuiltBackends built = render::built_backends();
    check(built.count >= 1 && built.count <= 2, "at least one renderer is built into this game");
    for (const render::Backend b : built) check(render::backend_built(b), "listed renderer is built in");
    check(!render::backend_built(render::Backend::Auto), "Auto is not a concrete renderer");
    check(render::default_backend() == built.data[0], "default renderer is the first built one");
    check(render::effective_backend(render::Backend::Auto) == built.data[0], "Auto resolves to the concrete one");
    check(std::string(render::backend_label(render::Backend::Direct3D9)) == "Direct3D 9" &&
              std::string(render::backend_label(render::Backend::OpenGl)) == "OpenGL",
          "renderer labels");
    for (const render::Backend b : {render::Backend::Direct3D9, render::Backend::OpenGl})
        if (!render::backend_built(b))
            check(render::effective_backend(b) == built.data[0], "unbuilt renderer resolves to the default one");
}

NFSU_TEST(settings_lobby_server) {
    Settings s;
    check(s.lobby == kDefaultLobby, "PLAY ONLINE has a server without a setting");
    parse_settings("lobby = example.org:4000\n", s);
    check(s.lobby == "example.org:4000" && format_settings(s).find("lobby = example.org:4000") != std::string::npos,
          "lobby is read and written");
    for (const char* wrong :
         {"lobby = a b\n", "lobby = :5\n", "lobby = host:\n", "lobby = host:70000\n", "lobby = h:1x\n"})
        parse_settings(wrong, s);
    check(s.lobby == "example.org:4000", "a wrong one changes nothing");
    check(nfsu::app::effective_settings(parse({"-background"}), "").lobby == kNoLobby &&
              nfsu::app::effective_settings(parse({"-background", "-lobby", "192.0.2.1"}), "").lobby == "192.0.2.1",
          "a hidden run asks no server unless it is told to");
}

NFSU_TEST(own_music_switch) {
    check(nfsu::app::effective_settings(parse({"-music-folder", "E:/Music", "-background"}), "").music_folder ==
              "E:/Music",
          "-music-folder also in a hidden run");
}

NFSU_TEST(settings_ini_and_command_line) {
    using nfsu::app::Options;
    check(parse({"-traffic", "3"}).traffic == 3 && parse({}).traffic == -1, "-traffic 0..3, sonst je Rennen");
    check(parse({"-start-scene", "on"}).start_scene == true && parse({"-start-scene", "off"}).start_scene == false &&
              !parse({}).start_scene,
          "-start-scene");
    check(parse({"-street-props", "off"}).street_props == StreetPropsMode::Off && !parse({}).street_props,
          "-street-props");
    bool refused = false;
    try {
        parse({"-traffic", "4"});
    } catch (const std::exception&) {
        refused = true;
    }
    check(refused, "-traffic 4 wird abgelehnt");
    check(parse({"-skipintro"}).skip_intro == 1, "-skipintro setzt 1");
    check(parse({"-intro"}).skip_intro == 0, "-intro setzt 0");
    check(parse({}).skip_intro == -1, "ohne Schalter: aus ini oder Vorgabe");

    // Reihenfolge an einer echten Datei
    const TempFolder folder("nfsu_test_settings");
    const std::string ini = folder.file("nfsu_test_settings.ini");
    Settings file;
    file.skip_intro = false;
    file.display.width = 1280;
    file.display.height = 960;
    file.display.vsync = false;
    check(save_settings(ini, file), "ini geschrieben");
    Options o;
    Settings e = nfsu::app::effective_settings(o, ini);
    check(!e.skip_intro && e.display.width == 1280, "ini geht vor der Vorgabe");
    check(!e.display.vsync, "vsync kommt aus der ini");
    o.skip_intro = 1;
    check(nfsu::app::effective_settings(o, ini).skip_intro, "Kommandozeile geht vor der ini");
    o.skip_intro = -1;
    o.background = true;
    e = nfsu::app::effective_settings(o, ini);
    check(e.skip_intro && e.display.width == 1024 && !e.display.integer_scale,
          "Hintergrundlauf liest die ini nicht (1024x768, frei skaliert)");
    remove_file(ini);
}

NFSU_TEST(display_live_settings_and_saved_renderer) {
    using namespace nfsu::app;
    const TempFolder folder("nfsu_test_display");
    const std::string ini = folder.file("nfsu.ini");
    Settings saved;
    saved.display.width = 640;
    saved.display.height = 480;
    saved.display.renderer = render::Backend::Direct3D9;
    saved.display.vsync = true;
    check(save_settings(ini, saved), "ini written");
    // As if -renderer opengl had overridden the saved d3d9 for this run.
    DisplaySettings active = saved.display;
    active.renderer = render::Backend::OpenGl;
    const bool automated = false;
    Display d(active, automated, ini);
    d.request(d.settings());
    Settings file;
    load_settings(ini, file);
    check(file.display.renderer == render::Backend::Direct3D9, "request keeps the saved renderer on a CLI override");
    DisplaySettings wanted = d.settings();
    wanted.vsync = false;
    d.request_live(wanted);
    check(!d.settings().vsync && d.pending(), "VSync applies at once");
    Settings after;
    load_settings(ini, after);
    check(!after.display.vsync && after.display.renderer == render::Backend::Direct3D9,
          "VSync is saved, the saved renderer stays");
    DisplaySettings explicit_change = d.settings();
    explicit_change.renderer = render::Backend::Auto;
    d.request(explicit_change);
    Settings changed;
    load_settings(ini, changed);
    check(changed.display.renderer == render::Backend::Auto, "an explicit renderer change is written");
    check(d.pending(), "a VSync change stays pending when a following request has the same settings");
    remove_file(ini);
}

}  // namespace nfsu::test
