# re-nfsu-launcher.exe (docs/launcher.md): gleiche XP-Bauweise wie die Engine (v141_xp, statische Runtime,
# Subsystem 5.01), kein Fremdcode.

# Logik ohne Fenster, auch für nfsu_test (tests/test_launcher.cpp).
add_library(nfsu_launcher_logic STATIC launcher_logic.cpp launcher_logic.h)
target_include_directories(nfsu_launcher_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nfsu_launcher_logic PUBLIC nfsu_engine)

add_executable(re_nfsu_launcher WIN32 main.cpp controls.cpp controls.h option_page.cpp option_page.h resource.h
               launcher.rc
               ${CMAKE_SOURCE_DIR}/winui/dialog.manifest)
# Das Manifest steckt schon in der .rc; Ninja (tools/check.ps1) bettete es sonst doppelt ein (CVT1100).
set_source_files_properties(${CMAKE_SOURCE_DIR}/winui/dialog.manifest PROPERTIES HEADER_FILE_ONLY ON)
set_target_properties(re_nfsu_launcher PROPERTIES OUTPUT_NAME re-nfsu-launcher
                      LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO")
# uxtheme: Hintergrund der Reiterseiten (ab XP).
target_link_libraries(re_nfsu_launcher PRIVATE nfsu_launcher_logic nfsu_winui uxtheme)
