# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE NFSU_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_library(nfsu_engine STATIC ${NFSU_ENGINE_SOURCES})
target_include_directories(nfsu_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
# dsound: Tonausgabe (engine/audio/device.cpp), dsound.lib aus dem Windows SDK 7.1A, XP-tauglich.
target_link_libraries(nfsu_engine PUBLIC d3d9 dsound)
