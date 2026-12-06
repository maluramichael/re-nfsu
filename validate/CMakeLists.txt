# nfsu_validate.exe: Massenprüfung und Offscreen-Rendering aller Spieldaten (docs/module-validation.md).
# D3D-freie Teile liegen in engine/validation (dort vom Test erreichbar), hier nur Offscreen-Gerät, Bühne und Ablauf.
file(GLOB NFSU_VALIDATE_SOURCES CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/*.cpp ${CMAKE_CURRENT_SOURCE_DIR}/*.h)
add_executable(nfsu_validate ${NFSU_VALIDATE_SOURCES})
target_link_libraries(nfsu_validate PRIVATE nfsu_engine)
# Konsole für Fortschritt und Exitcode; 32-Bit-Prozess mit großem Adressraum (Stadt + Dateiprüfung im selben Lauf).
set_target_properties(nfsu_validate PROPERTIES LINK_FLAGS "/SUBSYSTEM:CONSOLE,5.01 /LARGEADDRESSAWARE")
# tools/build.ps1 kopiert nur nfsu.exe und nfsu_test.exe; deshalb legt das Ziel sich selbst nach .local/bin.
# Nicht in den Prüf-Builds: dort überschriebe die ASan- oder Debug-Exe die normale in .local/bin.
if(NOT RE_CHECK)
  add_custom_command(TARGET nfsu_validate POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_SOURCE_DIR}/.local/bin
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_FILE:nfsu_validate> ${CMAKE_SOURCE_DIR}/.local/bin/)
endif()
