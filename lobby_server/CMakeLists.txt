# nfsu-lobby: Lobby-Server (docs/module-net.md). Zwei Wege:
#   - im Projekt (Windows, tools/build.ps1): add_subdirectory(lobby_server) aus der obersten CMakeLists.txt, Toolset
#     v141_xp, läuft wie die Engine ab XP.
#   - allein (Linux, Container): make -C lobby_server (Dockerfile), braucht nur g++ mit C++17 und BSD-Sockets.
# Nur engine/net, keine Fremdbibliotheken, keine Windows-Header außer Winsock.
add_executable(nfsu-lobby main.cpp
  ${CMAKE_SOURCE_DIR}/engine/net/lobby.cpp
  ${CMAKE_SOURCE_DIR}/engine/net/lobby_protocol.cpp)
target_include_directories(nfsu-lobby PRIVATE ${CMAKE_SOURCE_DIR}/engine)
if(WIN32)
  target_link_libraries(nfsu-lobby PRIVATE ws2_32)
  set_target_properties(nfsu-lobby PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
endif()
