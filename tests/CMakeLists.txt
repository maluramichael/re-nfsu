# Ein Testprogramm aus allen tests/test_*.cpp. Jede Datei registriert ihre Fälle mit NFSU_TEST (check.h).
file(GLOB NFSU_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
if(NOT WIN32 AND NOT NFSU_MAC_GFX)
  # Zwischenstand macOS (docs/macos.md): Tests, die Direct3D 9 oder Windows-Fenster brauchen, folgen mit dem Grafik-Teil.
  set(_nfsu_gfx_tests)
  foreach(f ${NFSU_TEST_SOURCES})
    file(STRINGS ${f} _hit REGEX "d3d9\\.h|gfx/device\\.h|gfx/|Device |windows\\.h|launcher/|platform/window\\.h|scene/|fx/|hud/hud|feng_renderer|front_end\\.h|validation/offscreen|menu_mode|race_mode" LIMIT_COUNT 1)
    if(_hit)
      list(APPEND _nfsu_gfx_tests ${f})
    endif()
  endforeach()
  list(REMOVE_ITEM NFSU_TEST_SOURCES ${_nfsu_gfx_tests})
endif()
add_executable(nfsu_test ${NFSU_TEST_SOURCES})
if(WIN32)
  target_link_libraries(nfsu_test PRIVATE nfsu_engine nfsu_launcher_logic)
else()
  target_link_libraries(nfsu_test PRIVATE nfsu_engine)
endif()
# main() aus anvil (src/test_main.cpp); ohne Global/GlobalB.lzc im Datenordner werden die Daten-Fälle übersprungen.
re_test_main(nfsu_test NFSU Global/GlobalB.lzc)
if(WIN32)
  # Konsolenprogramm, Subsystem-Version 5.01 für XP.
  set_target_properties(nfsu_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
endif()
# Prüf-Builds (tools/check.ps1): ASan (Schatten, Redzones, Quarantäne) und der Debug-Heap sprengen mit Spieldaten die
# 2 GB Adressraum eines 32-Bit-Prozesses. Die Speichergrenze (NFSU_TEST_MEM_MB) gilt weiter.
if(WIN32 AND RE_CHECK)
  set_property(TARGET nfsu_test APPEND_STRING PROPERTY LINK_FLAGS " /LARGEADDRESSAWARE")
endif()
# Referenz-Prüfsummen unter tests/data (Filme gegen ffmpeg).
target_compile_definitions(nfsu_test PRIVATE NFSU_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# Die Kommandozeile der App (Vorrang vor nfsu.ini) läuft im Test mit, ebenso die Brücke Rennen -> Ton.
target_sources(nfsu_test PRIVATE ${CMAKE_SOURCE_DIR}/app/options.cpp ${CMAKE_SOURCE_DIR}/app/race_sound_input.cpp)
