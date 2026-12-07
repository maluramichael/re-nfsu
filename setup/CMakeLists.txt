# re-nfsu-setup.exe: Setup für Spieler ohne Build-Umgebung (docs/installer.md). Bringt nfsu.exe und den Launcher als
# RCDATA mit, keine Spieldateien. Gleiche XP-Bauweise wie die Engine (v141_xp, statische Runtime, Subsystem 5.01).

# 2000: Engine, 2001: Launcher, 2002: LICENSE, 2003: NOTICE (IDR_* in resource.h).
set(payload "2000 RCDATA \"$<TARGET_FILE:nfsu>\"\n2001 RCDATA \"$<TARGET_FILE:re_nfsu_launcher>\"\n")
string(APPEND payload "2002 RCDATA \"${CMAKE_SOURCE_DIR}/LICENSE\"\n2003 RCDATA \"${CMAKE_SOURCE_DIR}/NOTICE\"\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc" CONTENT "${payload}")
add_executable(re_nfsu_setup WIN32 setup.cpp installer.cpp installer.h resource.h setup.rc
               ${CMAKE_SOURCE_DIR}/winui/dialog.manifest "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc")
add_dependencies(re_nfsu_setup nfsu re_nfsu_launcher)
# Das Manifest steckt schon in der .rc; Ninja (tools/check.ps1) bettete es sonst doppelt ein (CVT1100).
set_source_files_properties(${CMAKE_SOURCE_DIR}/winui/dialog.manifest PROPERTIES HEADER_FILE_ONLY ON)
set_target_properties(re_nfsu_setup PROPERTIES OUTPUT_NAME re-nfsu-setup
                      LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO")
target_link_libraries(re_nfsu_setup PRIVATE nfsu_winui)
