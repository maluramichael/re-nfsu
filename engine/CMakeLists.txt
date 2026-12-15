# Alle Quellen unter engine/ per Glob: parallele Arbeit an Modulen braucht keine gemeinsame Dateiliste.
file(GLOB_RECURSE NFSU_ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)

# Je Teil und Plattform eine Datei (file_win32.cpp / file_posix.cpp, window.cpp / window_sdl.cpp, ...): der Glob nimmt
# die der Zielplattform (docs/macos.md).
if(WIN32)
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(posix|sdl|mac)\\.(cpp|h)$")
else()
  list(FILTER NFSU_ENGINE_SOURCES EXCLUDE REGEX "_(win32|dsound)\\.(cpp|h)$")
endif()

# Zwischenstand macOS (docs/macos.md): solange der Grafik-Teil fehlt, bleiben alle Dateien draußen, die Direct3D 9
# brauchen (gfx/, Renderer von Frontend, HUD, Szene, Effekte).
if(NOT WIN32 AND NOT NFSU_MAC_GFX)
  # Alle Dateien, die d3d9.h direkt oder über einen eigenen Header einbinden (drei Durchgänge reichen für die Tiefe).
  set(_nfsu_d3d_names "d3d9\\.h|IDirect3D|D3DCOLOR")
  set(_nfsu_d3d_sources)
  foreach(pass RANGE 1 4)
    foreach(f ${NFSU_ENGINE_SOURCES})
      list(FIND _nfsu_d3d_sources ${f} _known)
      if(_known EQUAL -1)
        file(STRINGS ${f} _hit REGEX "${_nfsu_d3d_names}" LIMIT_COUNT 1)
        if(_hit)
          list(APPEND _nfsu_d3d_sources ${f})
          get_filename_component(_dir ${f} DIRECTORY)
          get_filename_component(_dir ${_dir} NAME)
          get_filename_component(_base ${f} NAME)
          if(_base MATCHES "\\.h$")
            set(_nfsu_d3d_names "${_nfsu_d3d_names}|include \"${_dir}/${_base}\"")
          endif()
        endif()
      endif()
    endforeach()
  endforeach()
  list(REMOVE_ITEM NFSU_ENGINE_SOURCES ${_nfsu_d3d_sources})
endif()

if(WIN32)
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
  set(NFSU_SHADER_HEADERS)
endif()

# Eigenes Ziel für die erzeugten Shader-Header: tools/check.ps1 braucht sie schon beim Lint.
add_custom_target(nfsu_shaders DEPENDS ${NFSU_SHADER_HEADERS})
add_library(nfsu_engine STATIC ${NFSU_ENGINE_SOURCES} ${NFSU_SHADER_HEADERS})
target_include_directories(nfsu_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_BINARY_DIR})
if(WIN32)
  # dsound: Tonausgabe (engine/audio/device_dsound.cpp), dsound.lib aus dem Windows SDK 7.1A, XP-tauglich.
  # d3d9.dll wird zur Laufzeit geladen (gfx/device.cpp), deshalb kein d3d9.lib.
  target_link_libraries(nfsu_engine PUBLIC dsound dinput8 anvil::core)
else()
  target_link_libraries(nfsu_engine PUBLIC anvil::core anvil::sdl)
endif()
