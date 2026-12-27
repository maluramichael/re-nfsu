# Enhanced look

The game draws as the original does. With the enhanced look it uses what graphics cards can do since then, on the same city, cars and textures. It is off by default and changes only the picture, never how a race runs.

Switch it on in the launcher (Picture, Look), with `look = enhanced` in `nfsu.ini` or with `-look enhanced`. It takes effect at the next start. The line `Renderer:` in `nfsu.log` names the look.

| What | Original look | Enhanced look | Code |
|---|---|---|---|
| Edges | hard steps | four samples per pixel | `engine/gfx/multisample.*`, `engine/fx/post_process.*` |
| Trees, fences | a pixel is there or not | OpenGL: soft edges. Direct3D 9: as in the original | `shaders/gl/prelude.ps.glsl` |
| Textures at a flat angle (road) | blurred | sharp far ahead, up to 16 samples along the slope | samplers of the backends |
| Road reflection, car reflection, rear view mirror | 320 x 240, 128, 256 pixels wide | four times as many in each direction | `render::picture_scale` |
| Reflections on glass and curved metal | single points flicker | smaller versions of the picture where it is squeezed together | `CubeTexture::build_levels` |
| Paint | light at the corners of the triangles | light for every pixel, highlights may be brighter than white | `shaders/carsmooth.*` |
| Bright places (neon, lamps, headlights) | cut off at white | 16 bits per channel, they glow into their surroundings | `engine/fx/glow.*` |
| Headlights of the player's car | shine through everything | cars, walls, posts and fences throw shadows | `engine/gfx/lamp_shadow.*` |

Not from the original, chosen by eye: the strength of the glow (constants in `glow.cpp`), the smooth edges of the shadows and how far off a surface a shadow starts (`shaders/lampshadow.hlsli`).

## Renderers

Direct3D 9 and OpenGL both have it, with shader model 2 on Direct3D 9. The backend asks the graphics card what it can do:

- fewer than four samples: edges stay hard.
- no target with 16 bits per channel: no shadows of the headlights, and what is brighter than white is cut off before it glows.

Not tried yet: Windows XP and macOS.

## Cost

Measured on Windows 11 with an RTX 3090 and OpenGL, track 1003 at 1920 x 1080, hidden, with `NFSU_GL_PROFILE=finish`. Other programs used the card at the same time, so this is the best of two runs and only a rough figure.

| Median per frame | Original look | Enhanced look |
|---|---|---|
| Drawing (processor) | 2.0 ms | 2.8 ms |
| Waiting for the graphics card | 2.7 ms | 3.4 ms |

## Checks

- `render_multisampling` and `render_headlight_shadow` run against every backend and need no game data.
- With `look = original` no pixel may change: take a picture with `-shot` and `-fixed-dt 0.0333` before and after a change and compare the files.
