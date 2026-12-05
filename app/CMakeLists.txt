# nfsu.exe: Hauptschleife (main.cpp) und je Spielmodus eine Klasse (mode.h). Alle Quellen per Glob.
file(GLOB NFSU_APP_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(nfsu WIN32 ${NFSU_APP_SOURCES} nfsu.rc)
target_link_libraries(nfsu PRIVATE nfsu_engine)
set_target_properties(nfsu PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
