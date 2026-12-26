// Was als "kein Gerät" gilt und wie so ein Fall in test-results.json landet (no_device.h, HANDBUCH.md Abschnitt 22).
#include <string>

#include "check.h"
#include "core/background.h"
#include "gfx/device.h"
#include "platform/os.h"
#include "platform/window.h"

namespace nfsu::test {

NFSU_TEST(gfx_no_device_only) {
#if NFSU_D3D9
    check(is_no_device(D3DERR_NOTAVAILABLE) && is_no_device(D3DERR_DEVICELOST),
          "0x8876086A und 0x88760868: kein Gerät");
    check(!is_no_device(D3DERR_INVALIDCALL) && !is_no_device(D3DERR_OUTOFVIDEOMEMORY) && !is_no_device(E_FAIL),
          "jeder andere HRESULT bleibt ein Fehler");
#else
    check(true, "kein Direct3D-9-Gerät mit diesem Renderer");
#endif

    // So schreibt anvils src/test_main.cpp die Datei.
    const std::string before =
        "{\n  \"cases\": {\n    \"a\": true,\n    \"b\": false,\n    \"c\": true\n  },\n  \"skipped\": [\n  ]\n}\n";
    check(mark_skipped(before, {"c", "b", "a"}) ==
              "{\n  \"cases\": {\n    \"b\": false\n  },\n  \"skipped\": [\n    \"a\",\n    \"c\"\n  ]\n}\n",
          "bestandene Namen wandern nach skipped, ein gescheiterter bleibt");
    check(mark_skipped(before, {"fehlt"}).empty(), "unbekannter Name: kein Ergebnis statt eines falschen");
}

NFSU_TEST(gfx_cmdline_filter_detection) {
    check(!cmdline_has_filter_argument(""), "empty command line has no filter");
    check(!cmdline_has_filter_argument(std::string("nfsu_test\0Global", 16)), "two arguments: no filter");
    check(!cmdline_has_filter_argument(std::string("nfsu_test\0Global\0", 17)),
          "trailing NUL after two arguments: no filter");
    check(cmdline_has_filter_argument(std::string("nfsu_test\0Global\0filter", 23)),
          "third non-empty argument is a filter (no trailing NUL)");
    check(cmdline_has_filter_argument(std::string("nfsu_test\0Global\0filter\0", 24)),
          "third non-empty argument is a filter");
    check(!cmdline_has_filter_argument(std::string("nfsu_test\0Global\0\0", 18)), "empty third argument is no filter");
    check(!cmdline_has_filter_argument(std::string("nfsu_test\0Global\0\0other", 23)),
          "empty third argument followed by another argument is no filter");
}

#if NFSU_D3D9
// Gerät ohne Rastern für unbeaufsichtigte Läufe (#3741). NFSU_SOFTWARE_DEVICE tut so, als gäbe die Grafikkarte nichts
// her.
NFSU_TEST(gfx_null_device_for_unseen_runs) {
    set_background_mode();
    SetEnvironmentVariableA("NFSU_SOFTWARE_DEVICE", "1");
    const bool shown = false;
    const Window w("nfsu test null device", 320, 240, shown);
    Device null_device(w.handle(), w.width(), w.height(), WithoutGpu::NullDevice);
    check(null_device.begin_frame(0xFF000000), "Gerät ohne Rastern: Bild beginnt");
    null_device.end_frame();
    check(null_device.get() != nullptr && null_device.width() == w.width(),
          "Gerät ohne Rastern: Puffer in Fenstergröße");
    SetEnvironmentVariableA("NFSU_SOFTWARE_DEVICE", nullptr);
}
#endif

}  // namespace nfsu::test
