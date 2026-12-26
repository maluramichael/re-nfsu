# re-nfsu-launcher.exe (docs/launcher.md): the launcher of anvil with the settings of this game, built like
# the engine (v141_xp, static runtime, subsystem 5.01).

# What the game adds to anvil's launcher, without a window, also for nfsu_test (tests/test_launcher.cpp).
add_library(nfsu_launcher_logic STATIC nfsu_launcher.cpp nfsu_launcher.h)
target_include_directories(nfsu_launcher_logic PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(nfsu_launcher_logic PUBLIC anvil::launcher_ui nfsu_engine)
anvil_embed(nfsu_launcher_logic nfsu_title art/title.png)
anvil_embed(nfsu_launcher_logic nfsu_lettering art/lettering.png)
anvil_embed(nfsu_launcher_logic nfsu_spine art/spine.png)
anvil_embed(nfsu_launcher_logic nfsu_icon ${CMAKE_SOURCE_DIR}/docs/images/icon.png)

add_executable(re_nfsu_launcher WIN32 main.cpp launcher.rc)
set_target_properties(re_nfsu_launcher PROPERTIES OUTPUT_NAME re-nfsu-launcher)
if(WIN32)
  set_target_properties(re_nfsu_launcher PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
endif()
target_link_libraries(re_nfsu_launcher PRIVATE nfsu_launcher_logic)
