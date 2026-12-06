# Gemeinsames Fensterwerk von re-nfsu-launcher.exe und re-nfsu-setup.exe (Dialog, Testschalter, Texte).
add_library(nfsu_winui STATIC dialog.cpp dialog.h game_status.cpp game_status.h text.cpp text.h)
target_include_directories(nfsu_winui PUBLIC ${CMAKE_SOURCE_DIR})
target_compile_definitions(nfsu_winui PUBLIC UNICODE _UNICODE)
# comctl32 (Reiter), shell32 (Ordnerwahl), ole32 (COM), alle auf XP SP3.
target_link_libraries(nfsu_winui PUBLIC nfsu_engine comctl32 shell32 ole32 user32 gdi32)
