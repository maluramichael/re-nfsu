# Console gamma

The game shows its picture as the original for PC does. With console gamma every finished frame is bent like the output of the Xbox 360: dark places get darker, black and white stay. It is off by default and changes only the picture, never how a race runs.

Switch it on in the launcher (Picture, Gamma), with `gamma = console` in `nfsu.ini` or with `-gamma console`. It takes effect at the next start and works with every renderer and with the [enhanced look](enhanced-look.md). The line `Renderer:` in `nfsu.log` names it.

It is the last step before the frame is shown, after menus, HUD and borders, so pictures of `-shot` and recorded videos have it too. Code: `engine/fx/console_gamma.*`, `shaders/consolegamma.*`.

## The curve

Each channel is bent by itself: a straight line with slope 0.54 near black, a power of 1.13 above, blended until about 0.1 of white. The curve and its numbers come from the widescreen fix of ThirteenAG ([WidescreenFixesPack](https://github.com/ThirteenAG/WidescreenFixesPack), `includes/postfx/postfx.fx`, `X360GammaApprox`, there `ConsoleGamma`). No code was taken. We have not measured a console.

As a check, the same grey values as sRGB, stored with the piecewise curve of the console's graphics chip (four straight pieces, as the emulator [Xenia](https://github.com/xenia-canary/xenia-canary) documents it in `src/xenia/gpu/xenos.cc`):

| Grey | 0 | 16 | 26 | 64 | 128 | 191 | 255 |
|---|---|---|---|---|---|---|---|
| Curve of the fix, used here | 0 | 6 | 12 | 48 | 116 | 184 | 255 |
| Piecewise curve | 0 | 5 | 11 | 52 | 119 | 195 | 255 |

Both darken the shadows alike. In bright places the curve of the fix is up to about 11 steps darker.

## Checks

- `console_gamma_curve` checks grey values, `render_console_gamma` the pass on every backend. Both need no game data.
- With `gamma = original` the pass does not run, and no pixel may change.
