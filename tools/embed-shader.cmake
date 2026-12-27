# Writes the header of one shader (engine/CMakeLists.txt): the GLSL text as a zero terminated byte field and, on Windows,
# the Direct3D 9 bytecode that fxc made of its HLSL partner.
#   cmake -DIN=<file.glsl> -DOUT=<name_vs.h> -DNAME=<name>_vs [-DBYTECODE=<fxc header>] -P embed-shader.cmake
file(READ ${IN} _hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
set(_include "")
set(_d3d9 nullptr)
if(BYTECODE)
  set(_include "#include \"platform/os.h\"\n#include \"shaders/d3d9/${NAME}.h\"\n")
  set(_d3d9 g_${NAME}_d3d9)
endif()
file(WRITE ${OUT} "// Made from ${IN}, do not edit.
#pragma once
#include \"render/types.h\"
${_include}inline constexpr unsigned char g_${NAME}_glsl[] = {${_bytes}0x00};
inline const nfsu::render::ShaderCode g_${NAME} = {reinterpret_cast<const char*>(g_${NAME}_glsl), ${_d3d9}};
")
