add_executable(nfsu WIN32 main.cpp)
target_link_libraries(nfsu PRIVATE nfsu_engine)
set_target_properties(nfsu PROPERTIES LINK_FLAGS "/SUBSYSTEM:WINDOWS,5.01")
