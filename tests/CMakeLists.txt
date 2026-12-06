# Ein Testprogramm aus allen tests/test_*.cpp. Jede Datei registriert ihre Fälle mit NFSU_TEST (check.h).
file(GLOB NFSU_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(nfsu_test ${NFSU_TEST_SOURCES})
target_link_libraries(nfsu_test PRIVATE nfsu_engine nfsu_launcher_logic)
# main() aus common/src/test_main.cpp; ohne Global/GlobalB.lzc im Datenordner werden die Daten-Fälle übersprungen.
re_test_main(nfsu_test NFSU Global/GlobalB.lzc)
# Konsolenprogramm, Subsystem-Version 5.01 für XP.
set_target_properties(nfsu_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
# Referenz-Prüfsummen unter tests/data (Filme gegen ffmpeg).
target_compile_definitions(nfsu_test PRIVATE NFSU_TESTS_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
# Die Kommandozeile der App (Vorrang vor nfsu.ini) läuft im Test mit.
target_sources(nfsu_test PRIVATE ${CMAKE_SOURCE_DIR}/app/options.cpp)
