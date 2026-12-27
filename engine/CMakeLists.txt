# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE NFSU_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)

# Je Teil und Plattform eine Datei (file_win32.cpp / file_posix.cpp, window_win32.cpp / window_sdl.cpp, ...): der
# Glob nimmt die der Zielplattform (docs/macos.md). Rendererdateien wählt der Renderer, nicht die Plattform.
if(WIN32)
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(posix|sdl|mac|linux)\\.(cpp|h)$")
elseif(APPLE)
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(win32|dsound|linux)\\.(cpp|h)$")
else()
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(win32|dsound|mac)\\.(cpp|h)$")
endif()
if(NFSU_RENDERER_RESOLVED STREQUAL "D3D9")
  # Renderer files: shared translation units call the selected backend implementation (*_d3d9.cpp).
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_gl\\.(cpp|h)$")
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "/render/gl/")
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "/gfx/native_(render|sprite)\\.(cpp|h)$")
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "/scene/world_pack\\.(cpp|h)$")
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "/platform/gl_context_sdl\\.(cpp|h)$")
else()
  # Native renderer (OpenGL): D3D9-only helpers are out.
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_d3d9\\.(cpp|h)$")
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "/gfx/shader\\.(cpp|h)$")
endif()

if(NFSU_RENDERER_RESOLVED STREQUAL "D3D9")
  # Shader: shaders/<name>.vs.hlsl und shaders/<name>.ps.hlsl werden beim Bauen mit fxc aus dem Windows 10 SDK
  # zu Bytecode-Headern (vs_2_0 / ps_2_0, Einstieg main) übersetzt: <build>/shaders/<name>_vs.h mit
  # "const BYTE g_<name>_vs[]". Zur Laufzeit braucht es damit weder D3DX noch einen Compiler (XP-tauglich).
  # fxc kann kein ps_1_x mehr; vs_2_0/ps_2_0 laufen auf jeder DirectX-9-Karte mit Shader Model 2 (XP-Testrechner: GeForce 7800).
  find_program(NFSU_FXC fxc
    HINTS "C:/Program Files (x86)/Windows Kits/10/bin/10.0.26100.0/x86"
    PATHS "C:/Program Files (x86)/Windows Kits/10/bin"
    PATH_SUFFIXES x86)
  if(NOT NFSU_FXC)
    message(FATAL_ERROR "fxc.exe nicht gefunden (Windows 10 SDK)")
  endif()
  file(GLOB NFSU_SHADER_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/*.hlsl)
  set(NFSU_SHADER_HEADERS)
  foreach(src ${NFSU_SHADER_SOURCES})
    get_filename_component(file ${src} NAME)                 # car.vs.hlsl
    string(REGEX MATCH "^(.+)\\.(vs|ps)\\.hlsl$" ok ${file})
    if(NOT ok)
      message(FATAL_ERROR "Shader ${file}: Name muss <name>.vs.hlsl oder <name>.ps.hlsl sein")
    endif()
    set(name ${CMAKE_MATCH_1})
    set(stage ${CMAKE_MATCH_2})
    set(out ${CMAKE_BINARY_DIR}/shaders/${name}_${stage}.h)
    add_custom_command(OUTPUT ${out}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders
      COMMAND ${NFSU_FXC} /nologo /O3 /T ${stage}_2_0 /E main /Vn g_${name}_${stage} /Fh ${out} ${src}
      DEPENDS ${src} ${CMAKE_SOURCE_DIR}/shaders/common.hlsli
      COMMENT "fxc ${file}" VERBATIM)
    list(APPEND NFSU_SHADER_HEADERS ${out})
  endforeach()
else()
  # Native renderer (OpenGL): dieselben Namen und Felder, aber GLSL-Text aus shaders/gl/ statt Bytecode.
  file(GLOB NFSU_SHADER_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/shaders/gl/*.glsl)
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
    add_custom_command(OUTPUT ${out}
      COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/shaders
      COMMAND ${CMAKE_COMMAND} -DIN=${src} -DOUT=${out} -DNAME=g_${name}_${stage} -P ${CMAKE_SOURCE_DIR}/tools/embed-glsl.cmake
      DEPENDS ${src} ${CMAKE_SOURCE_DIR}/tools/embed-glsl.cmake
      COMMENT "glsl ${file}" VERBATIM)
    list(APPEND NFSU_SHADER_HEADERS ${out})
  endforeach()
endif()

# Eigenes Ziel für die erzeugten Shader-Header: tools/check.py braucht sie schon beim Lint.
add_custom_target(nfsu_shaders DEPENDS ${NFSU_SHADER_HEADERS})
add_library(nfsu_engine STATIC ${NFSU_ENGINE_SOURCES} ${NFSU_SHADER_HEADERS})
target_include_directories(nfsu_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_BINARY_DIR})
if(NFSU_RENDERER_RESOLVED STREQUAL "D3D9")
  target_compile_definitions(nfsu_engine PUBLIC NFSU_D3D9=1 NFSU_OPENGL=0)
else()
  target_compile_definitions(nfsu_engine PUBLIC NFSU_D3D9=0 NFSU_OPENGL=1)
endif()
if(WIN32)
  # dsound: Tonausgabe (engine/audio/device_dsound.cpp), dsound.lib aus dem Windows SDK 7.1A, XP-tauglich.
  # ws2_32: UDP socket (engine/platform/udp_socket_win32.cpp).
  target_link_libraries(nfsu_engine PUBLIC dsound dinput8 ws2_32 anvil::core)
else()
  target_link_libraries(nfsu_engine PUBLIC anvil::core anvil::sdl)
  if(APPLE)
    target_link_libraries(nfsu_engine PUBLIC "-framework CoreText" "-framework CoreGraphics" "-framework CoreFoundation")
  endif()
endif()
if(NFSU_RENDERER_RESOLVED STREQUAL "OPENGL")
  if(APPLE)
    target_link_libraries(nfsu_engine PUBLIC "-framework OpenGL")
  else()
    find_package(OpenGL REQUIRED)
    target_link_libraries(nfsu_engine PUBLIC OpenGL::GL)
  endif()
endif()
# D3D9: d3d9.dll wird zur Laufzeit geladen (gfx/device.cpp), deshalb kein d3d9.lib.
