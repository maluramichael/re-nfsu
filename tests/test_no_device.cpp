// Was als "kein Gerät" gilt und wie so ein Fall in test-results.json landet (no_device.h, HANDBUCH.md Abschnitt 22).
#include <string>

#include "check.h"
#include "gfx/device.h"

namespace nfsu::test {

NFSU_TEST(gfx_no_device_only) {
    check(is_no_device(D3DERR_NOTAVAILABLE) && is_no_device(D3DERR_DEVICELOST),
          "0x8876086A und 0x88760868: kein Gerät");
    check(!is_no_device(D3DERR_INVALIDCALL) && !is_no_device(D3DERR_OUTOFVIDEOMEMORY) && !is_no_device(E_FAIL),
          "jeder andere HRESULT bleibt ein Fehler");

    // So schreibt anvils src/test_main.cpp die Datei.
    const std::string before =
        "{\n  \"cases\": {\n    \"a\": true,\n    \"b\": false,\n    \"c\": true\n  },\n  \"skipped\": [\n  ]\n}\n";
    check(mark_skipped(before, {"c", "b", "a"}) ==
              "{\n  \"cases\": {\n    \"b\": false\n  },\n  \"skipped\": [\n    \"a\",\n    \"c\"\n  ]\n}\n",
          "bestandene Namen wandern nach skipped, ein gescheiterter bleibt");
    check(mark_skipped(before, {"fehlt"}).empty(), "unbekannter Name: kein Ergebnis statt eines falschen");
}

}  // namespace nfsu::test
