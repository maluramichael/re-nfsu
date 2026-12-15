# Bettet einen GLSL-Text als Byte-Feld ein (macOS-Gegenstück zu fxc, siehe engine/CMakeLists.txt):
#   cmake -DIN=<datei.glsl> -DOUT=<name_vs.h> -DNAME=g_<name>_vs -P embed-glsl.cmake
# Das Feld endet mit einer Null, die GL-Teilmenge von Direct3D 9 liest es als Zeichenkette.
file(READ ${IN} _hex HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," _bytes "${_hex}")
file(WRITE ${OUT} "// Erzeugt aus ${IN}, nicht bearbeiten.\n#pragma once\nconst BYTE ${NAME}[] = {${_bytes}0x00};\n")
