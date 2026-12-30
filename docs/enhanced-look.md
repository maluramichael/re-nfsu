# Enhanced look

The game draws as the original does. With the enhanced look it uses what graphics cards can do since then, on the same city, cars and textures. It is off by default and changes only the picture, never how a race runs.

Switch it on in the launcher (Picture, Look), with `look = enhanced` in `nfsu.ini` or with `-look enhanced`. It takes effect at the next start. The line `Renderer:` in `nfsu.log` names the look.

| What | Original look | Enhanced look | Code |
|---|---|---|---|
| Edges | hard steps | four samples per pixel | `engine/gfx/multisample.*`, `engine/fx/post_process.*` |
| Trees, fences | a pixel is there or not | OpenGL: soft edges. Direct3D 9: as in the original | `shaders/gl/prelude.ps.glsl` |
| Textures at a flat angle (road) | blurred | sharp far ahead, up to 16 samples along the slope | samplers of the backends |
| Car reflection | 128 x 128 per side | 512 x 512 | `render::picture_scale` |
| Road reflection | 320 x 240, [grows with the screen](#size-of-the-reflections) | at least 1280 x 960 | `render::road_reflection_size` |
| Rear view mirror | 256 x 64, grows with the screen | at least 1024 x 256 | `render::rear_view_size` |
| Reflections on glass and curved metal | single points flicker | smaller versions of the picture where it is squeezed together | `CubeTexture::build_levels` |
| Paint | light at the corners of the triangles | light for every pixel, highlights may be brighter than white | `shaders/carsmooth.*` |
| Bright places (neon, lamps, headlights) | cut off at white | 16 bits per channel, they glow into their surroundings | `engine/fx/glow.*` |
| Headlights of the player's car | shine through everything | cars, walls, posts and fences throw shadows | `engine/gfx/lamp_shadow.*` |

Not from the original, chosen by eye: the strength of the glow (constants in `glow.cpp`), the smooth edges of the shadows and how far off a surface a shadow starts (`shaders/lampshadow.hlsli`).

In races the enhanced look keeps its own scene target for smooth edges and glow even when Motion Blur and Light Trails are switched off. The original Light Glow row only controls the original flares and lamp glow; the enhanced bloom stays part of the look.

## Size of the reflections

The original draws the wet road and the rear view mirror into pictures of a fixed size, made for a screen of 640 x 480. On a large screen they show coarse steps. So both grow with the screen, in both looks, and stay as fine against the rest of the picture as at 640 x 480:

| Screen | Road, original look | Mirror, original look | Road, enhanced look | Mirror, enhanced look |
|---|---|---|---|---|
| 640 x 480 and smaller | 320 x 240 | 256 x 64 | 1280 x 960 | 1024 x 256 |
| 1920 x 1080 | 960 x 540 | 576 x 144 | 1280 x 960 | 1024 x 256 |
| 3840 x 2160 | 1920 x 1080 | 1152 x 288 | 1920 x 1080 | 1152 x 288 |

The road gets half the screen in each direction, the mirror 64 lines for every 480 of the screen. The wet road of the menu grows too. In split screen the size comes from the whole screen.

`reflections = original` in `nfsu.ini`, `-reflections original` or the launcher (Picture, Reflections in water and mirror) keeps the sizes of the first row. If the graphics card refuses the large picture, the game takes the size of the first row and says so in `nfsu.log` (`engine/gfx/offscreen_picture.*`).

## Renderers

Direct3D 9 and OpenGL both have it, with shader model 2 on Direct3D 9. The backend asks the graphics card what it can do:

- fewer than four samples: edges stay hard.
- no target with 16 bits per channel: no shadows of the headlights, and what is brighter than white is cut off before it glows.

Not tried yet: Windows XP.

## Cost

Measured on Windows 11 with an RTX 3090 and OpenGL, track 1003 at 1920 x 1080, hidden, with `NFSU_GL_PROFILE=finish`. Other programs used the card at the same time, so this is the best of two runs and only a rough figure.

| Median per frame | Original look | Enhanced look |
|---|---|---|
| Drawing (processor) | 2.0 ms | 2.8 ms |
| Waiting for the graphics card | 2.7 ms | 3.4 ms |

The larger reflections alone cost nothing that could be measured on the same card in the original look: the puddle on track 1005 at 3840 x 2130 takes 3.7 to 3.9 ms per frame with OpenGL and 2.1 ms with Direct3D 9 (there without waiting for the card), with 320 x 240 as with half the screen. A picture of track 1001 with the mirror at 3840 x 2160 stays at about 1.0 ms with OpenGL and 1.3 ms with Direct3D 9. A weak graphics card was not tried.

## Checks

- `render_multisampling` and `render_headlight_shadow` run against every backend and need no game data.
- With `look = original` no pixel may change: take a picture with `-shot` and `-fixed-dt 0.0333` before and after a change and compare the files. Above 640 x 480 pass `-reflections original` to compare with versions before the reflections grew.
