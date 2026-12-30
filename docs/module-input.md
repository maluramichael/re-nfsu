# Input: vibration and force feedback

Speed.exe 1.4 plays force feedback on DirectInput devices only (its "EZ Wheel" wrapper, 0x418e10). The car of the human player drives it from 0x429620. re-nfsu works out the same effects in `engine/game/force_feedback` (no device needed) and plays them in `engine/platform/joystick*` (which effect changes when: `engine/platform/feedback_effects`).

"Vibration" under OPTIONS, Controller (also in the pause menu), the launcher, the F10 menu and `vibration=on|off` in `nfsu.ini` switch it. It is on at first. Hidden runs (background mode) never move a device.

## When what plays

Strengths are DirectInput units, 0 to 10000.

| Event | Effect | Strength | Address |
|---|---|---|---|
| All menus, before the start, after the finish | centring spring | 7000 | 0x405ba2 |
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

## The spring in the menus

The original plays it wherever no race runs, the main menu included:

- The program looks for wheels once at its start (0x405660, called from 0x574249), not only for a race.
- The main loop polls the controllers in every frame (0x573cb0), also in its branch without a race (0x447991). That poll calls 0x405980.
- 0x405980 looks at the race object ([0x7361e8]) and skips the effects only if a race is loaded and its state is 4 (running). Leaving a race sets the pointer to 0 (0x449ab1). Otherwise it stops all other effects of both wheels and plays the spring of 7000.

In re-nfsu `MenuWheel` (`engine/frontend/menu_wheel`) keeps the first controller open while the main menu is shown. Hidden runs, scripted runs (`-keys`) and the autopilot open none, and neither does the menu with vibration switched off.

## Devices

- **Wheel or pad with DirectInput force feedback (Windows):** the effects above, on the steering axis. The game takes the device exclusively when the first effect plays.
- **XInput pad (Windows):** the original leaves it still. re-nfsu uses the strong motor for the pulse and the light motor for the surface. The n-th game controller is taken to be XInput user n (assumption).
- **Wheel under macOS and Linux (SDL):** a device whose `SDL_Haptic` reports a constant force plays the same effects on the steering axis. It gets what it reports: without a damper that is left out, and without a spring its built-in self-centring (`SDL_HapticSetAutocenter`, on macOS only on or off) takes the strength of the spring. That is the case for Logitech wheels on Linux, whose driver `hid-lg4ff` reports only constant force and self-centring (Linux 7.4, `drivers/hid/hid-lg4ff.c` 88). The self-centring is switched off when the game takes the wheel and when it lets go; after a crash it stays on. SDL 2 has no square wave, so the pulse and the rough road swing as a sine there.
- **Pad under macOS and Linux (SDL):** the two motors through `SDL_JoystickRumble`.

## Not built or not read

- The original plays the menu spring on two wheels, re-nfsu only on the first one. Films and loading screens between the menu and a race let go of the wheel here.
- 0x429620 plays a spring of 7058 while a flag of the car (`[car+0x18]+0x21`) is off. Its meaning is not read; re-nfsu shows the menu spring there instead.
- The last argument of the pulse (20000, 0x41a8c0) is not read and not built.
- Nothing was felt on real hardware yet: direction and strength of the forces need a wheel.

## Test

`force_feedback_signals` (tests/test_force_feedback.cpp) checks every row of the table without a device, `force_feedback_menu_spring` the wheel in the main menu, `force_feedback_effects` the choice of effects for what a device reports.
