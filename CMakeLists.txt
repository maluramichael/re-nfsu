# NFSU-Engine. Bauen: uv run --no-project python -I tools/build.py (Windows) bzw. tools/build-linux.sh / tools/build-mac.sh.
# Windows XP baut mit Visual Studio 2022, Toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 als Mindestversion).
# macOS und Linux: docs/macos.md, docs/linux.md. Womit gezeichnet wird: engine/render/device.cpp.
cmake_minimum_required(VERSION 3.20)
project(nfsu LANGUAGES CXX)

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
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.10.0)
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
  if(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
    # gcc guesses the first two from its optimiser: false alarms with std::optional, and others in each version. They
    # stay warnings, so that a build with a gcc we never tried does not fail. The third takes every reference returned
    # by a function that was given a temporary string for a dangling one (gcc 13 and later).
    add_compile_options(-Wno-error=maybe-uninitialized -Wno-error=format-truncation -Wno-dangling-reference)
  endif()
endif()

# Errors of MSVC that clang reports only on request.
include(cmake/ReWarnings.cmake)

add_subdirectory(engine)
if(WIN32)
  add_subdirectory(winui)
endif()
add_subdirectory(app)
add_subdirectory(launcher)
if(WIN32)
  add_subdirectory(setup)  # nach app und launcher: bettet beide ein
endif()
add_subdirectory(tests)
if(WIN32)
  add_subdirectory(validate)
  add_subdirectory(lobby_server)  # Lobby-Server (Container auf dem Game-Master-Server), nur engine/net
endif()
