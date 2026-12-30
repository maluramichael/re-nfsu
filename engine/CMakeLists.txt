# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE NFSU_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)

# Je Teil und Plattform eine Datei (file_win32.cpp / file_posix.cpp, window_win32.cpp / window_sdl.cpp, ...): der
# Glob nimmt die der Zielplattform (docs/macos.md).
if(WIN32)
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(posix|sdl|mac|linux)\\.(cpp|h)$")
elseif(APPLE)
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(win32|dsound|linux)\\.(cpp|h)$")
else()
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(win32|dsound|mac)\\.(cpp|h)$")
endif()
# Backends of the renderer (engine/render/device.h): OpenGL everywhere, Direct3D 9 on Windows.
if(NOT WIN32)
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "/render/d3d9/")
endif()
# What is really built in, not what the platform could have: the option screens and the startup fallback ask this.
set(NFSU_RENDER_D3D9_BUILT OFF)
set(NFSU_RENDER_OPENGL_BUILT OFF)
set(_backend_sources ${NFSU_ENGINE_SOURCES})
list(FILTER _backend_sources INCLUDE REGEX "/render/d3d9/")
if(_backend_sources)
  set(NFSU_RENDER_D3D9_BUILT ON)
endif()
set(_backend_sources ${NFSU_ENGINE_SOURCES})
list(FILTER _backend_sources INCLUDE REGEX "/render/gl/")
if(_backend_sources)
  set(NFSU_RENDER_OPENGL_BUILT ON)
endif()

# Shaders: shaders/gl/<name>.<vs|ps>.glsl for OpenGL, shaders/<name>.<vs|ps>.hlsl for Direct3D 9. Both end up in
# <build>/shaders/<name>_<stage>.h as render::ShaderCode g_<name>_<stage>, so a drawing module names one shader and the
# backend takes its language. HLSL is compiled here with fxc from the Windows 10 SDK (vs_2_0 / ps_2_0, entry main):
# at run time neither D3DX nor a compiler is needed, which suits XP. fxc knows no ps_1_x any more; shader model 2 runs on
# every DirectX 9 card that has it (XP test machine: GeForce 7800).
if(WIN32)
  find_program(NFSU_FXC fxc
    HINTS "C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x86"
    PATHS "C:/Program Files (x86)/Windows Kits/10/bin"
    PATH_SUFFIXES x86)
  if(NOT NFSU_FXC)
    message(FATAL_ERROR "fxc.exe nicht gefunden (Windows 10 SDK)")
  endif()
endif()
file(GLOB NFSU_SHADER_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/gl/*.glsl)
file(GLOB NFSU_HLSL_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.hlsl)
set(NFSU_SHADER_HEADERS)
foreach(src ${NFSU_SHADER_SOURCES})
  get_filename_component(file ${src} NAME)                 # car.vs.glsl
  string(REGEX MATCH "^(.+)\\.(vs|ps)\\.glsl$" ok ${file})
  if(NOT ok)
    message(FATAL_ERROR "Shader ${file}: Name muss <name>.vs.glsl oder <name>.ps.glsl sein")
  endif()
  set(name ${CMAKE_MATCH_1})
  set(stage ${CMAKE_MATCH_2})
  set(out ${CMAKE_BINARY_DIR}/shaders/${name}_${stage}.h)
  set(hlsl ${CMAKE_SOURCE_DIR}/shaders/${name}.${stage}.hlsl)
  set(bytecode)
  list(REMOVE_ITEM NFSU_HLSL_SOURCES ${hlsl})
  if(WIN32 AND EXISTS ${hlsl})
    set(bytecode ${CMAKE_BINARY_DIR}/shaders/d3d9/${name}_${stage}.h)
    add_custom_command(OUTPUT ${bytecode}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders/d3d9
      COMMAND ${NFSU_FXC} /nologo /O3 /T ${stage}_2_0 /E main /Vn g_${name}_${stage}_d3d9 /Fh ${bytecode} ${hlsl}
      DEPENDS ${hlsl} ${CMAKE_SOURCE_DIR}/shaders/common.hlsli
      COMMENT "fxc ${name}.${stage}.hlsl" VERBATIM)
  endif()
  add_custom_command(OUTPUT ${out}
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders
    COMMAND ${CMAKE_COMMAND} -DIN=${src} -DOUT=${out} -DNAME=${name}_${stage} -DBYTECODE=${bytecode}
            -P ${CMAKE_SOURCE_DIR}/tools/embed-shader.cmake
    DEPENDS ${src} ${bytecode} ${CMAKE_SOURCE_DIR}/tools/embed-shader.cmake
    COMMENT "glsl ${file}" VERBATIM)
  list(APPEND NFSU_SHADER_HEADERS ${out} ${bytecode})
endforeach()
if(NFSU_HLSL_SOURCES)
  message(FATAL_ERROR "Shaders without a partner in shaders/gl: ${NFSU_HLSL_SOURCES}")
endif()

# Eigenes Ziel für die erzeugten Shader-Header: tools/check.py braucht sie schon beim Lint.
add_custom_target(nfsu_shaders DEPENDS ${NFSU_SHADER_HEADERS})
add_library(nfsu_engine STATIC ${NFSU_ENGINE_SOURCES} ${NFSU_SHADER_HEADERS})
target_include_directories(nfsu_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_BINARY_DIR})
if(NFSU_RENDER_D3D9_BUILT)
  target_compile_definitions(nfsu_engine PUBLIC NFSU_RENDER_D3D9=1)
endif()
if(NFSU_RENDER_OPENGL_BUILT)
  target_compile_definitions(nfsu_engine PUBLIC NFSU_RENDER_OPENGL=1)
endif()
if(WIN32)
  # dsound: Tonausgabe (engine/audio/device_dsound.cpp), dsound.lib aus dem Windows SDK 7.1A, XP-tauglich.
  # ws2_32: UDP socket (engine/platform/udp_socket_win32.cpp).
  target_link_libraries(nfsu_engine PUBLIC dsound dinput8 ws2_32 anvil::core anvil::mp3)
else()
  target_link_libraries(nfsu_engine PUBLIC anvil::core anvil::sdl anvil::mp3)
  if(APPLE)
    target_link_libraries(nfsu_engine PUBLIC "-framework CoreText" "-framework CoreGraphics" "-framework CoreFoundation")
  else()
    target_link_libraries(nfsu_engine PRIVATE anvil::launcher_ui)  # text_bitmap_linux.cpp: canvas and built-in fonts
  endif()
endif()
if(NOT WIN32)
  if(APPLE)
    target_link_libraries(nfsu_engine PUBLIC "-framework OpenGL")
  else()
    find_package(OpenGL REQUIRED)
    target_link_libraries(nfsu_engine PUBLIC OpenGL::GL)
  endif()
endif()
# d3d9.dll and opengl32.dll are loaded at run time (render/d3d9/d3d9_device.cpp, platform/gl_context_win32.cpp): no
# d3d9.lib and no opengl32.lib.
