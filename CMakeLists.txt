# NFSU-Engine für Windows XP. Bauen: pwsh -File tools/build.ps1
# Erzeugt mit Visual Studio 2022, Toolset v141_xp (C++17, Windows SDK 7.1A, XP SP3 als Mindestversion).
cmake_minimum_required(VERSION 3.20)
project(nfsu LANGUAGES CXX)

# Die Prüf-Builds von tools/check.ps1 (RE_CHECK, v143 mit Ninja) sind die einzige Ausnahme.
if(NOT RE_CHECK AND (NOT CMAKE_GENERATOR_TOOLSET STREQUAL "v141_xp" OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4))
  message(FATAL_ERROR "Nur mit -A Win32 -T v141_xp konfigurieren (tools/build.ps1)")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Statische Runtime: auf XP liegt keine passende VC-Runtime bereit.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# /W4 /WX stehen weiter unten, nach anvil: sie gelten nur für den eigenen Code, anvil setzt seine Warnungen selbst.
add_compile_options(/utf-8 /EHsc /Zc:threadSafeInit- /Zc:__cplusplus)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _WIN32_WINNT=0x0501 WINVER=0x0501 _CRT_SECURE_NO_WARNINGS)
# Versionsnummer für Launcher und Setup (tools/build.ps1 -Version x.y.z, im Workflow Tag oder dev-<commit>).
set(NFSU_VERSION "0.0.0" CACHE STRING "Versionsnummer von re-nfsu")
add_compile_definitions(NFSU_VERSION="${NFSU_VERSION}")
# XP verlangt Subsystem-Version 5.01 im PE-Kopf, gesetzt je Ziel (app/, tests/).
include(cmake/ReCheck.cmake)

# Gemeinsamer Code der Nachbauten: anvil (https://github.com/maluramichael/anvil), immer auf einem festen Tag, nie auf
# master. Tag anheben: uv run --no-project python -I tools/anvil_bump.py --to latest --cmd "pwsh -File tools/build.ps1"
# (das Spiel hat kein ctest). Lokal live gegen einen Checkout: -DFETCHCONTENT_SOURCE_DIR_ANVIL=<pfad>.
# lobby_server/Dockerfile liest den Tag aus der FetchContent_Declare-Zeile.
include(FetchContent)
FetchContent_Declare(anvil GIT_REPOSITORY https://github.com/maluramichael/anvil.git GIT_TAG v0.1.0)
set(ANVIL_BUILD_TESTS OFF)
FetchContent_MakeAvailable(anvil)

# Warnungen nur für den eigenen Code (add_compile_options gilt für alles, was danach angelegt wird).
add_compile_options(/W4 /WX)

add_subdirectory(engine)
add_subdirectory(winui)
add_subdirectory(app)
add_subdirectory(launcher)
add_subdirectory(setup)  # nach app und launcher: bettet beide ein
add_subdirectory(tests)
add_subdirectory(validate)
add_subdirectory(lobby_server)  # Lobby-Server (Container auf dem Game-Master-Server), nur engine/net
