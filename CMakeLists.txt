# NFSU-Engine. Bauen: uv run --no-project python -I tools/build.py (Windows) bzw. tools/build-linux.sh / tools/build-mac.sh.
# Windows XP baut mit Visual Studio 2022, Toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 als Mindestversion).
# Renderer (D3D9/OPENGL) und Plattform sind getrennt wählbar; siehe docs/macos.md und docs/linux.md.
cmake_minimum_required(VERSION 3.20)
project(nfsu LANGUAGES CXX)

# Renderer selection: D3D9 is the Windows default (XP-compatible), OpenGL the macOS/Linux default.
# Linux/macOS never use D3D9; Windows OpenGL is not supported yet.
set(NFSU_RENDERER "AUTO" CACHE STRING "Renderer: AUTO, D3D9, OPENGL")
set_property(CACHE NFSU_RENDERER PROPERTY STRINGS "AUTO" "D3D9" "OPENGL")
if(NFSU_RENDERER STREQUAL "AUTO")
  if(WIN32)
    set(NFSU_RENDERER_RESOLVED "D3D9")
  else()
    set(NFSU_RENDERER_RESOLVED "OPENGL")
  endif()
elseif(NFSU_RENDERER STREQUAL "D3D9" OR NFSU_RENDERER STREQUAL "OPENGL")
  set(NFSU_RENDERER_RESOLVED "${NFSU_RENDERER}")
else()
  message(FATAL_ERROR "NFSU_RENDERER must be AUTO, D3D9 or OPENGL (got '${NFSU_RENDERER}')")
endif()

if(NFSU_RENDERER_RESOLVED STREQUAL "D3D9" AND NOT WIN32)
  message(FATAL_ERROR "NFSU_RENDERER=D3D9 is only available on Windows; use OPENGL on Linux/macOS")
endif()
if(WIN32 AND NFSU_RENDERER_RESOLVED STREQUAL "OPENGL")
  message(FATAL_ERROR "NFSU_RENDERER=OPENGL on Windows is not supported yet; use NFSU_RENDERER=D3D9")
endif()

# Windows: nur mit dem XP-Toolset v141_xp (Win32). Die Prüf-Builds von tools/check.py (RE_CHECK, v143 mit Ninja) sind
# die einzige Ausnahme. macOS (arm64, tools/build-mac.sh) und Linux bauen die Engine nativ mit SDL2 (docs/macos.md).
if(WIN32 AND NOT RE_CHECK AND (NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4))
  message(FATAL_ERROR "Nur mit -A Win32 -T v141_xp konfigurieren (tools/build.py)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(WIN32)
  # Statische Runtime: auf XP liegt keine passende VC-Runtime bereit.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

  # /W4 /WX stehen weiter unten, nach anvil: sie gelten nur für den eigenen Code, anvil setzt seine Warnungen selbst.
  add_compile_options(/utf-8 /EHsc /Zc:threadSafeInit- /Zc:__cplusplus)
  add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0501 WINVER=0x0501 _CRT_SECURE_NO_WARNINGS)
endif()

# Renderer compile definitions are attached to nfsu_engine in engine/CMakeLists.txt (PUBLIC), so they reach
# app/tests/launcher but do not leak into third-party targets such as anvil.
# Versionsnummer für Launcher und Setup (tools/build.py --version x.y.z, im Workflow Tag oder dev-<commit>).
set(NFSU_VERSION "0.0.0" CACHE STRING "Versionsnummer von re-nfsu")
add_compile_definitions(NFSU_VERSION="${NFSU_VERSION}")
# XP verlangt Subsystem-Version 5.01 im PE-Kopf, gesetzt je Ziel (app/, tests/).
include(cmake/ReCheck.cmake)

# Gemeinsamer Code der Nachbauten: anvil (https://github.com/maluramichael/anvil), immer auf einem festen Tag, nie auf
# master. Tag anheben: uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "uv run --no-project python -I tools/build.py"
# (das Spiel hat kein ctest). Lokal live gegen einen Checkout: -DFETCHCONTENT_SOURCE_DIR_ANVIL=<pfad>.
# lobby_server/Dockerfile liest den Tag aus der FetchContent_Declare-Zeile.
include(FetchContent)
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.9.2)
set(ANVIL_BUILD_TESTS OFF)
if(NOT WIN32)
  set(ANVIL_SDL ON)  # Fenster, Ton und Tasten über SDL2 (anvil::sdl)
endif()
FetchContent_MakeAvailable(anvil)

# Warnungen nur für den eigenen Code (add_compile_options gilt für alles, was danach angelegt wird).
if(WIN32)
  add_compile_options(/W4 /WX)
else()
  # -ffp-contract=off: Gleitkomma rechnet wie MSVC x86 (keine fusionierten Multiplikationen).
  add_compile_options(-Wall -Wextra -Werror -ffp-contract=off)
endif()

# Errors of MSVC that clang reports only on request.
include(cmake/ReWarnings.cmake)

add_subdirectory(engine)
if(WIN32)
  add_subdirectory(winui)
endif()
add_subdirectory(app)
if(WIN32 OR APPLE)
  add_subdirectory(launcher)
endif()
if(WIN32)
  add_subdirectory(setup)  # nach app und launcher: bettet beide ein
endif()
add_subdirectory(tests)
if(WIN32)
  add_subdirectory(validate)
  add_subdirectory(lobby_server)  # Lobby-Server (Container auf dem Game-Master-Server), nur engine/net
endif()
