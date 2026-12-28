# Input: vibration and force feedback

Speed.exe 1.4 plays force feedback on DirectInput devices only (its "EZ Wheel" wrapper, 0x418e10). The car of the human player drives it from 0x429620. re-nfsu works out the same effects in `engine/game/force_feedback` (no device needed) and plays them in `engine/platform/joystick*` (which effect changes when: `engine/platform/feedback_effects`).

"Vibration" under OPTIONS, Controller (also in the pause menu), the launcher, the F10 menu and `vibration=on|off` in `nfsu.ini` switch it. It is on at first. Hidden runs (background mode) never move a device.

## When what plays

Strengths are DirectInput units, 0 to 10000.

| Event | Effect | Strength | Address |
|---|---|---|---|
| Pause menu, before the start, after the finish | centring spring | 7000 | 0x405ba2 |
| Front tyres push sideways, above 1 m/s | constant force | side force of both front tyres / 17 kN * 8627, at most 8627 | 0x429620 |
| Slow car | damper | 8627 standing, fading to 0 at 13 m/s | 0x41a6c0 |
| Puddle under a front wheel above 23 m/s | negative damper, the wheel goes loose | -10000 | 0x41af40 |
| More than 4 m/s lost in one frame | 150 ms square pulse, period 75 ms | (loss - 4) / 15 * 10000 | 0x41a8c0 |
| Bump stops hit (sum of the frame over 0.05) | the same pulse | sum / 4 * 6667 | 0x41a8c0 |
| Rough surface under a front wheel | periodic shaking | see below, full at 13 m/s | 0x41b210 |
| Both front wheels in the air | all but the pulse rest | | 0x41b670 |

The two pulses share one pause of 0.15 s.

Surfaces, strength in steps of 0 to 255: the two front wheels are added and halved, so one wheel on the verge shakes half as much.

| Surface | Strength | Period in ms | Waveform |
|---|---|---|---|
| dirt | 130 | 80 | sine |
| gravel | 110 | 80 | sine |
| rough road | 70 | 90 | square |
| cobblestone | 120 | 100 | square |
| grass | 100 | 40 | triangle |

The waveform comes from the second front wheel alone, as in the original.

## Devices

- **Wheel or pad with DirectInput force feedback (Windows):** the effects above, on the steering axis. The game takes the device exclusively when the first effect plays.
- **XInput pad (Windows):** the original leaves it still. re-nfsu uses the strong motor for the pulse and the light motor for the surface. The n-th game controller is taken to be XInput user n (assumption).
- **Wheel under macOS and Linux (SDL):** a device whose `SDL_Haptic` reports a constant force plays the same effects on the steering axis. It gets what it reports and nothing else: without a spring or damper these are left out. SDL 2 has no square wave, so the pulse and the rough road swing as a sine there.
- **Pad under macOS and Linux (SDL):** the two motors through `SDL_JoystickRumble`.

## Not built or not read

- The centring spring of the menus plays in the pause menu and around the race, not in the main menu, which opens no controller.
- 0x429620 plays a spring of 7058 while a flag of the car (`[car+0x18]+0x21`) is off. Its meaning is not read; re-nfsu shows the menu spring there instead.
- The last argument of the pulse (20000, 0x41a8c0) is not read and not built.
- Nothing was felt on real hardware yet: direction and strength of the forces need a wheel.

## Test

`force_feedback_signals` (tests/test_force_feedback.cpp) checks every row of the table without a device, `force_feedback_effects` the choice of effects for what a device reports.
