add_executable(nfsu_test test_assets.cpp)
target_link_libraries(nfsu_test PRIVATE nfsu_engine)
# Konsolenprogramm, Subsystem-Version 5.01 für XP.
set_target_properties(nfsu_test PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01")
