# Ein Testprogramm aus allen tests/test_*.cpp. Jede Datei registriert ihre Fälle mit NFSU_TEST (check.h).
file(GLOB NFSU_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
if(NOT WIN32)
  # Fälle, die Win32 selbst prüfen (Fensternachrichten, Registry, Job Object, CreateProcess): auf macOS
  # ersetzt durch die Hintergrundläufe der Engine (docs/macos.md).
  list(FILTER NFSU_TEST_SOURCES EXCLUDE REGEX "/test_(display|game_folder|installer|mem_limit|teleport_keys|validate_scenarios)\\.cpp$")
  if(NOT APPLE)
    list(FILTER NFSU_TEST_SOURCES EXCLUDE REGEX "/test_launcher\\.cpp$")  # no launcher on Linux yet
    # Linux hat noch keine TextBitmap-Plattform (engine/platform/text_bitmap_linux.cpp).
    list(FILTER NFSU_TEST_SOURCES EXCLUDE REGEX "/test_text_bitmap\\.cpp$")
  endif()
else()
  list(FILTER NFSU_TEST_SOURCES EXCLUDE REGEX "_posix\\.cpp$")
endif()
if(NFSU_RENDERER_RESOLVED STREQUAL "D3D9")
  list(FILTER NFSU_TEST_SOURCES EXCLUDE REGEX "_gl\\.(cpp|h)$")
  list(FILTER NFSU_TEST_SOURCES EXCLUDE REGEX "/test_render_smoke\\.cpp$")
else()
  list(FILTER NFSU_TEST_SOURCES EXCLUDE REGEX "_d3d9\\.(cpp|h)$")
endif()
add_executable(nfsu_test ${NFSU_TEST_SOURCES})
if(WIN32 OR APPLE)
  target_link_libraries(nfsu_test PRIVATE nfsu_engine nfsu_launcher_logic)
else()
  target_link_libraries(nfsu_test PRIVATE nfsu_engine)
endif()
# test_movie_flow_posix.cpp and test_teleport_keys.cpp start the real program.
add_dependencies(nfsu_test nfsu)
target_compile_definitions(nfsu_test PRIVATE NFSU_APP_EXE="$<TARGET_FILE:nfsu>")
# The second process of test_game_session.cpp.
add_executable(nfsu_net_peer net_peer/main.cpp)
target_link_libraries(nfsu_net_peer PRIVATE nfsu_engine)
if(WIN32)
  set_target_properties(nfsu_net_peer PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
endif()
add_dependencies(nfsu_test nfsu_net_peer)
target_compile_definitions(nfsu_test PRIVATE NFSU_NET_PEER_EXE="$<TARGET_FILE:nfsu_net_peer>")
if(WIN32)
  # test_installer.cpp runs the built setup, which carries nfsu.exe and the launcher.
  add_dependencies(nfsu_test re_nfsu_setup)
  target_compile_definitions(nfsu_test PRIVATE NFSU_SETUP_EXE="$<TARGET_FILE:re_nfsu_setup>")
endif()
# main() aus anvil (src/test_main.cpp); ohne Global/GlobalB.lzc im Datenordner werden die Daten-Fälle übersprungen.
re_test_main(nfsu_test NFSU Global/GlobalB.lzc)
if(WIN32)
  # Konsolenprogramm, Subsystem-Version 5.01 für XP.
  set_target_properties(nfsu_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
endif()
# Prüf-Builds (tools/check.py): ASan (Schatten, Redzones, Quarantäne) und der Debug-Heap sprengen mit Spieldaten die
# 2 GB Adressraum eines 32-Bit-Prozesses. Die Speichergrenze (NFSU_TEST_MEM_MB) gilt weiter.
if(WIN32 AND RE_CHECK)
  set_property(TARGET nfsu_test APPEND_STRING PROPERTY LINK_FLAGS " /LARGEADDRESSAWARE")
endif()
# Referenz-Prüfsummen unter tests/data (Filme gegen ffmpeg).
target_compile_definitions(nfsu_test PRIVATE NFSU_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# Die Kommandozeile der App (Vorrang vor nfsu.ini) läuft im Test mit, ebenso die Brücke Rennen -> Ton.
target_sources(nfsu_test PRIVATE ${CMAKE_SOURCE_DIR}/app/options.cpp ${CMAKE_SOURCE_DIR}/app/autopilot_snapshot.cpp
                                 ${CMAKE_SOURCE_DIR}/app/race_sound_input.cpp)
re_reserve_windows_names(nfsu_test)
