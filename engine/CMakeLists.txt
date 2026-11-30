add_library(nfsu_engine STATIC
  core/file.cpp
  core/log.cpp
  assets/chunk.cpp
  assets/jdlz.cpp
  assets/texture_pack.cpp
  assets/solid.cpp
  platform/window.cpp
  gfx/device.cpp
  gfx/texture_cache.cpp
  gfx/model.cpp
)
target_include_directories(nfsu_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nfsu_engine PUBLIC d3d9)
