# Render backends

The game draws through one interface, `engine/render/device.h`. Behind it sits a backend: a folder in `engine/render/` that turns the calls into those of a graphics API. No file outside of these folders knows which one is running.

| Backend | Folder | Used on | Why |
|---|---|---|---|
| Direct3D 9, shader model 2 | `engine/render/d3d9` | Windows, XP included | The original draws with Direct3D 9. It is the only API with drivers for XP on every card of that time. |
| OpenGL 3.3 Core | `engine/render/gl` | macOS, Linux, by choice Windows | 3.3 is the minimum the renderer needs. macOS returns the highest core version its driver has (4.1 on current Macs). |

`renderer = auto | d3d9 | opengl` in `nfsu.ini`, `-renderer` or "Renderer*" in the launcher choose at start. `auto` is Direct3D 9 where it is built in, else OpenGL (on Windows both; other systems OpenGL only). CMake defines `NFSU_RENDER_D3D9` / `NFSU_RENDER_OPENGL` from the backend sources actually in the build; the options offer only those. One Windows program holds both. It loads `d3d9.dll` and `opengl32.dll` only when it uses them, so it starts on Windows XP without OpenGL 3.3. A renderer that cannot start gives way to another built one: the engine reports the failure, names the one that draws in `nfsu.log` and in a notice in the main menu, and resets `renderer = auto` only when the failed renderer was the saved selection (a `-renderer` override leaves the saved value unchanged). The line `Renderer:` there names the actual backend.
The in-game row under DISPLAY, Window Settings is "Renderer*": it shows the concrete backend (not Automatic), offers only built renderers, is greyed out with its value when the build has one, and asks with the quit dialog before saving. The change takes effect at the next start.

With OpenGL there is no exclusive full screen: the game takes a borderless window instead.

On Windows the game asks for a 4.1 core context and takes 3.3 when the driver refuses, which `nfsu.log` notes. To run this on a newer card, copy `nfsu.exe` or `nfsu_test.exe` into a folder of its own, put the 32 bit `opengl32.dll` and `libgallium_wgl.dll` of [mesa-dist-win](https://github.com/pal1000/mesa-dist-win) beside it (kept out of the repository) and set `GALLIUM_DRIVER=llvmpipe` and `MESA_GL_VERSION_OVERRIDE=3.3`. Without `GALLIUM_DRIVER` Mesa takes its Direct3D 12 driver, which ends the program with exit code 87 unless `dxil.dll` lies there too.

## What the interface asks for

It asks for what a Direct3D 9 card can do, so the same drawing code runs on XP. Newer features are not part of it.

- State is set as a whole with a pipeline (blending, depth, culling, alpha test, colour mask, vertex layout, program).
- Shader parameters are blocks in memory. OpenGL binds them as uniform buffers. Direct3D 9 has registers only, so a drawing module says beside the block which part goes to which registers (`ConstantRange`). Without that the whole block starts at vertex register 0.
- Instances: OpenGL draws them in one call. Direct3D 9 draws one call per instance with that instance's part of the block (`ConstantRange::instance_stride`).
- Indices have 16 bits where possible, with a base vertex. Not every Direct3D 9 card takes 32.
- Whoever may lose the device deals with it alone. Direct3D 9 has to free all render targets before a reset: the backend does that and makes them again. The game sees one frame left out.
- Pixels have their centre on whole numbers when vertices come in screen coordinates, as in Direct3D 9. The first row of a picture is the top one.
- Presentation waits for the screen (`set_vsync(true)`) or draws as fast as it can (`false`): Direct3D 9 switches `PresentationInterval`, OpenGL the swap interval (SDL / WGL).

## Shaders

Each shader exists in each language: `shaders/<name>.<vs|ps>.hlsl` for Direct3D 9 (compiled with `fxc` while building) and `shaders/gl/<name>.<vs|ps>.glsl` for OpenGL. The build puts both into one `render::ShaderCode g_<name>_<stage>`. A change goes into both files.

A vertex shader without an HLSL file is for vertices that are already in screen coordinates. Direct3D 9 needs no shader for them.

## Tests

- `tests/test_render_backend.cpp` is the contract: what is drawn where, blending, culling, targets, freed resources, a new window size. It runs against every backend of the platform, on Windows against both, and needs no game data. A backend that does not start makes the case count as skipped on Windows and fail everywhere else.
- `tools/compare_renderers.py` takes the same twelve scenes with Direct3D 9, OpenGL on Windows and OpenGL on Linux and compares the pictures. `--times` measures the frame times of both on Windows. On Windows both draw almost the same pixels. The pictures from Linux differ a little everywhere, because the software renderer there filters textures in its own way.

## Add a backend

1. Make a folder in `engine/render/` with a class derived from `render::Device` and a `create_device`.
2. Add the shader language as a field of `ShaderCode` and to `tools/embed-shader.cmake`.
3. Add its name to `engine/render/backend.h` and the launcher, and itself to `engine/render/device.cpp` and to the source lists in `engine/CMakeLists.txt`.
4. Make `render_*` of `tests/test_render_backend.cpp` pass, then compare the scenes.

A backend that can do more (a newer OpenGL with a better picture) keeps to the interface for everything the original draws. What it adds is an option that is off by default, as the [enhanced look](enhanced-look.md) is.
