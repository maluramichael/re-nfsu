"""Stops when two headers under engine/ define the same type name at top level, or when code outside a backend of the
renderer names a graphics API.

    uv run --no-project python -I tools/check_names.py

First step of tools/build.py. All modules share one namespace. Two different classes of the same name violate the One
Definition Rule; the linker says nothing for classes and inline functions and silently takes one of them (re-sacredgold:
RasterVertex in engine/model and engine/world, crash in the hero selection). Checked are definitions in column 0 of
headers. Nested types (indented) and types in .cpp files (anonymous namespaces) are left out.

Direct3D belongs into engine/render/d3d9, OpenGL into engine/render/gl, the rest draws with render::Device
(docs/render-backends.md). Comments may name them.
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
TYPE = re.compile(r"(?:struct|class|union|enum(?:\s+class)?)\s+([A-Za-z_]\w*)\s*(?:final\s*)?[:{]", re.ASCII)
OPEN = re.compile(r"namespace\s+([A-Za-z_][\w:]*)\s*\{", re.ASCII)
CLOSE = re.compile(r"\}\s*//\s*namespace")


GRAPHICS_API = re.compile(r"\b(?:IDirect3D\w+|Direct3DCreate9\w*|D3D[A-Z]+_\w+|gl[A-Z]\w*(?=\()|GL_[A-Z]\w+)|"
                          r"#include [<\"](?:d3d|GL/|OpenGL/|render/(?:d3d9|gl)/)", re.ASCII)
COMMENT = re.compile(r"//[^\n]*|/\*.*?\*/", re.DOTALL)
# The backends, the place that picks one, and the windows that make an OpenGL context.
MAY_NAME_API = ("engine/render/d3d9/", "engine/render/gl/", "engine/render/device.cpp", "engine/platform/gl_context",
                "engine/platform/window_sdl.cpp")


def graphics_api(text: str) -> list[str]:
    """The names of Direct3D and OpenGL in the code of one file, without its comments."""
    return sorted({found[0] for found in GRAPHICS_API.finditer(COMMENT.sub("", text))})


def check_graphics_api() -> None:
    bad = []
    for folder in ("app", "engine", "tests", "validate"):
        for file in sorted([*(REPO / folder).rglob("*.h"), *(REPO / folder).rglob("*.cpp")]):
            name = file.relative_to(REPO).as_posix()
            if not name.startswith(MAY_NAME_API) and (found := graphics_api(file.read_text(encoding="utf-8"))):
                bad.append(f"  {name}: {', '.join(found)}")
    if bad:
        sys.exit("\n".join(bad) + "\ngraphics API outside engine/render, please draw with render::Device")


def type_names(text: str) -> set[str]:
    """Full names of the types in one header. Namespaces are a stack from "namespace a::b {" to "}  // namespace",
    as clang-format writes them; whoever closes them without that comment has to change this rule."""
    stack: list[str] = []
    names = set()
    for line in text.splitlines():
        if found := OPEN.match(line):
            stack.append(found[1])
        elif CLOSE.match(line) and stack:
            stack.pop()
        elif found := TYPE.match(line):
            names.add("::".join([*stack, found[1]]))
    return names


def main() -> None:
    seen: dict[str, list[str]] = {}
    for header in sorted((REPO / "engine").rglob("*.h")):
        for name in type_names(header.read_text(encoding="utf-8")):
            seen.setdefault(name, []).append(header.relative_to(REPO).as_posix())
    double = {name: files for name, files in sorted(seen.items()) if len(files) > 1}
    for name, files in double.items():
        print(f"  {name}: {', '.join(files)}")
    if double:
        sys.exit("same type name in several headers (One Definition Rule), please rename")
    print(f"type names are unique ({len(seen)} types in headers)")
    check_graphics_api()


if __name__ == "__main__":
    main()
