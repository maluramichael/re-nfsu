# nfsu.exe: Hauptschleife (main.cpp) und je Spielmodus eine Klasse (mode.h). Alle Quellen per Glob; je Teil und
# Plattform eine Datei (<teil>_win32.cpp, ...), der Glob nimmt die der Zielplattform.
file(GLOB NFSU_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
if(WIN32)
  list(FILTER NFSU_APP_SOURCES EXCLUDE REGEX "_(posix|sdl|mac)\\.(cpp|h)$")
else()
  list(FILTER NFSU_APP_SOURCES EXCLUDE REGEX "_win32\\.(cpp|h)$")
endif()
if(WIN32)
  add_executable(nfsu WIN32 ${NFSU_APP_SOURCES} nfsu.rc)
  set_target_properties(nfsu PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
else()
  add_executable(nfsu ${NFSU_APP_SOURCES})
endif()
target_link_libraries(nfsu PRIVATE nfsu_engine anvil::lobby)  # lobby: sends the match report
re_reserve_windows_names(nfsu)
