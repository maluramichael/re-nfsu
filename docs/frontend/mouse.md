# Mouse in the menus

The PC original is played with the mouse. Our menus take it everywhere the original does: main menu, profiles, options and key bindings, garage, performance parts, race map, magazines, pause menu and the pages after a race. Addresses are from `Speed.exe 1.4`.

## How it works

| File | |
|---|---|
| `engine/platform/window*` | `Window::take_mouse`: position in pixels of the back buffer, moved, clicked, dragged and wheel since the last call. SDL reports points of the window, `window_sdl.cpp` turns them into pixels (Retina) |
| `engine/frontend/menu_mouse.*` | `menu_pointer`: pixel to menu screen, the exact inverse of the renderer. `MenuMouse`: what lies under the pointer |
| `engine/frontend/menu_bar.*` | the bar at the bottom left (`PC_menubar.fng`) and "QUIT TO WINDOWS ?" |
| `FrontEndFlow::point`, `PauseMenu::point`, `ResultsFlow::point` | what a movement or a click does on each page |

A click ends in the same `press(MenuKey)` as the key, so sound, locks and questions are the same for both. The pointer is converted with the rectangle the menu was last drawn into, so it fits at every scale, and over the borders it is the pointer of the system and hits nothing.

## Behaviour of the original

- **Pointer:** the texture `PC_CURSOR` (16 x 16) from `GLOBALB.BUN`, drawn after all packages (0x4f3030, called from 0x4fa0f0). In the front end it is always visible. We draw its top left corner at the pointer; the exact offset in the original is not measured.
- **State:** 0x4130d0 fills the mouse state at 0x706498. A click counts when the button goes down (0x7064b2), not when it is let go.
- **Hit test:** 0x4f7660 with the rectangle of 0x4f76c0. A picture is its position plus and minus half its size, a text its drawn width and height with its justification, a group the union of its children. Edges count.
- **Buttons:** 0x4eff20. The first button under the pointer gets the focus, but only while the pointer moves, so a resting pointer does not fight the keyboard. A click on it is Accept.
- **Arrows:** `mouse_over_L`, `_R`, `_U`, `_D` (0x4f7d30). `mouse_over_select` lies over the selected picture and is Accept. The pictures beside it are not clickable.
- **Options:** 0x4d1da0 in the main menu, 0x4c19e0 in the pause: `option_buttonL_NN` and `option_buttonR_NN` lower and raise the row, also for sliders. Setup Player HUD: 0x4d6690, `arrow_L_button_optionN` and `arrow_R_button_optionN`.
- **Graphics:** `PC_graphics.fng` and `PC_customize_graphics.fng` select the row under the pointer; their minus/plus and arrow buttons change the value (clicking the row switches an on/off setting, clicking a slider row steps right).
- **Race options of the quick race:** `optionN_arrow_L_button` and `optionN_arrow_R_button` change the value of a row, a click on a row or on "Accept" starts the race ([quick-race.md](quick-race.md)).
- **EA Trax:** 0x4d5120. `Left_button_01` and `Right_button_01` change the play mode, `_03` to `_06` switch the song of a row, but only of the chosen one. `UP_scrolling_arrow` and `DOWN_scrolling_arrow` scroll, the small ones with `01` beside "Move Track" move the song at once.
- **Colours:** 0x4dc3f0, the arrows `Colorpick_Arrow_*` around the colour and `Materialpick_Arrow_*` for the colour group. **Vinyl layers:** 0x4e3960, `mouse_over_L_02` and `_R_02` move the layer, `COLOUR_VINYL_BUTTON` opens its colours.
- **Bar:** `PC_menubar.fng` lies over every screen that has an object `DisplayMenuBar` (0x4f7f60). Objects called `back_tag`, `next_tag`, `quit_tag`, `customize_tag`, `stock_tag` and so on choose its entries (0x4f8000, 0x4e6ac0). Clicks: 0x4e7320. This is the way back by mouse, no package answers to the right button. While a question is open only BACK and NEXT work (0x4e7600; there QUIT stays active, but it would only ask again).
- **Garage camera:** holding the left button and dragging turns the car view (yaw from horizontal movement, elevation from vertical, `FEMouseCursor_CarOrbitX/Y` 0x7064a4/0x7064a8, rate 0.5 in 0x4b0c00); the wheel starts the free look (the distance limits are both 6, so it does not zoom; see below). Outside the garage the wheel does nothing, as in the original.

## Turning the car

0x4b0c00 runs in every frame behind the pages with a car: car selection, garage with all its lists, paint and vinyls, choice and trade of the career car, the car Samantha gives. The names stand at 0x707020. While `GenericDialog.fng` asks something it does nothing.

- **Dragging** with the left button, anywhere on the screen: sideways turns the camera around the car, down lifts it, up lowers it. Half a degree per count of the mouse in one frame of 1/60 s (0x6cc7dc, 0x6b6d00, 0x6b6d08), the elevation ends at 85 and 140 degrees. When the button goes up the camera stands still.
- **Wheel:** 0x4b0c00 is the only reader of 0x7064ac, so lists do not scroll. The wheel is meant to change the distance, but the lower and the upper limit are both 6 (0x6b6d28, 0x6b6d2c), so it never does. What it does is start the free look.
- **Free look** (state 3 of the camera, 0x4870c0): only the two angles belong to the player. Roll, field of view, offset and target go back to the standard view together (0x487f50: 75 and 50 degrees, 2.2 m per second). In the view of a part the camera therefore backs away to the whole car, in the standard view the wheel changes nothing that can be seen.
- It starts only when no camera move is under way, and ends when the page asks for a view, with every step in a list of parts (0x4b0150), or after 30 s without input in the view of a part (0x4b0a48). Only the standard view turns by itself after that time.

In code: `engine/scene/fe_free_look.*` and `MenuMode::look_around`. Read in the program, not watched in the running original. Three things differ on purpose:

- The original multiplies the way of the mouse with the frame time once more, so a slow computer turns the car further. Ours turns as at 60 frames per second.
- The way is counted in points of the menu screen, not in counts of the mouse.
- A click without a movement leaves the view of a part alone. In the original holding the button is enough.

The message 0x4b0c38ff that stood here before does not occur in the program (searched as a value in Speed.exe 1.4).

## Help texts at the pointer

The original has the code but never shows one. After one second of rest 0x41e670 looks for a text object with flag 0x10 under the pointer and shows the text `PCHELP_<label>` in `PC_ContextHelp.fng` (made in 0x41e4d0). None of the texts in the packages of the game has this flag, and no place was found that sets it later. The five texts that exist (Go Underground, Quick Race, Customize, Options, Play Online) say "context help goes here" in English and `German PCHELP_OPTIONS` and the like in other languages. So there is nothing to implement.

## Our own additions

- A click on a colour of the table selects it, one on a vinyl layer selects it or opens it.
- On the performance pages a click on a level looks at it, a second one takes it.
- On the EA Trax page a click on a row chooses its song.
- A click on the track of a slider moves it one step towards the pointer.
- The console hints of the packages ("Help", "Customize Car") are hidden where the bar lies.
- Q (quit) and Z (defaults, stock parts) work as the bar shows them; C still does the same as Z.
- Hovering makes no sound (assumption).
- Pages after the race without NEXT in the bar (shift statistics, rewards) go on with a click anywhere but on their arrows.

## Automated runs

Hidden runs (`NFSU_BACKGROUND`, `-background`), watched ones (`-showcase`), the autopilot, `-autodrive` and `-keys` ignore the real mouse. `-keys mouse:X:Y,click:X:Y` moves and clicks in points of the menu screen, 640 x 480 with the origin in the middle, through the same path as a real mouse. `drag:X:Y` is a way of X, Y points with the button held, `wheel` turns the wheel.

## Tests

`menu_mouse_pixels` (every pixel at five sizes and borders leads to the point drawn there), `menu_mouse_window_state`, `menu_mouse_main_menu_and_options`, `menu_mouse_trax`, `menu_mouse_profiles`, `menu_mouse_save_games`, `menu_mouse_garage`, `menu_mouse_race_map`, `menu_mouse_reward`, `menu_mouse_race_options`, `menu_mouse_pause`, `menu_mouse_results`, `menu_mouse_turns_the_car`, `menu_mouse_wheel_leaves_the_part`, `menu_mouse_no_help_texts`; on macOS and Linux also `window_hidden_runs_ignore_the_mouse` and `window_drags_while_the_button_is_down`.
