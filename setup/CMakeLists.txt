# re-nfsu-setup.exe: Setup für Spieler ohne Build-Umgebung (docs/installer.md). Bringt nfsu.exe und den Launcher als
# RCDATA mit, keine Spieldateien. Gleiche XP-Bauweise wie die Engine (v141_xp, statische Runtime, Subsystem 5.01).

# 2000: Engine, 2001: Launcher, 2002: LICENSE, 2003: NOTICE, 2004: THIRD_PARTY.md (IDR_* in resource.h).
set(payload "2000 RCDATA \"$<TARGET_FILE:nfsu>\"\n2001 RCDATA \"$<TARGET_FILE:re_nfsu_launcher>\"\n")
string(APPEND payload "2002 RCDATA \"${CMAKE_SOURCE_DIR}/LICENSE\"\n2003 RCDATA \"${CMAKE_SOURCE_DIR}/NOTICE\"\n")
string(APPEND payload "2004 RCDATA \"${CMAKE_SOURCE_DIR}/THIRD_PARTY.md\"\n")
file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc" CONTENT "${payload}")
# Ninja does not look into RCDATA: without this an incremental build keeps the old engine in the setup (Visual Studio
# tracks the files itself). The stamp is newer than the payload whenever one of the two programs was linked again.
add_custom_command(OUTPUT payload.stamp COMMAND ${CMAKE_COMMAND} -E touch payload.stamp
                   DEPENDS nfsu re_nfsu_launcher VERBATIM)
set_source_files_properties("${CMAKE_CURRENT_BINARY_DIR}/payload-${CMAKE_BUILD_TYPE}.rc"
                            PROPERTIES OBJECT_DEPENDS "${CMAKE_CURRENT_BINARY_DIR}/payload.stamp")
add_executable(re_nfsu_setup WIN32 setup.cpp installer.cpp installer.h resource.h setup.rc payload.stamp
               ${CMAKE_SOURCE_DIR}/winui/dialog.manifest "${CMAKE_CURRENT_BINARY_DIR}/payload-$<CONFIG>.rc")
add_dependencies(re_nfsu_setup nfsu re_nfsu_launcher)
# Das Manifest steckt schon in der .rc; Ninja (tools/check.py) bettete es sonst doppelt ein (CVT1100).
set_source_files_properties(${CMAKE_SOURCE_DIR}/winui/dialog.manifest PROPERTIES HEADER_FILE_ONLY ON)
set_target_properties(re_nfsu_setup PROPERTIES OUTPUT_NAME re-nfsu-setup
                      LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01 /MANIFEST:NO")
target_link_libraries(re_nfsu_setup PRIVATE nfsu_winui)
