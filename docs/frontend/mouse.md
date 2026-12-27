# Mouse in the menus

The PC original is played with the mouse. Our menus take it everywhere the original does: main menu, profiles, options and key bindings, garage, performance parts, race map, magazines, pause menu and the pages after a race. Addresses are from `Speed.exe 1.4`.

## How it works

| File | |
|---|---|
| `engine/platform/window*` | `Window::take_mouse`: position in pixels of the back buffer, moved and clicked since the last call. SDL reports points of the window, `window_sdl.cpp` turns them into pixels (Retina) |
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
- **Race options of the quick race:** `optionN_arrow_L_button` and `optionN_arrow_R_button` change the value of a row, a click on a row or on "Accept" starts the race ([quick-race.md](quick-race.md)).
- **EA Trax:** 0x4d5120. `Left_button_01` and `Right_button_01` change the play mode, `_03` to `_06` switch the song of a row, but only of the chosen one. `UP_scrolling_arrow` and `DOWN_scrolling_arrow` scroll, the small ones with `01` beside "Move Track" move the song at once.
- **Colours:** 0x4dc3f0, the arrows `Colorpick_Arrow_*` around the colour and `Materialpick_Arrow_*` for the colour group. **Vinyl layers:** 0x4e3960, `mouse_over_L_02` and `_R_02` move the layer, `COLOUR_VINYL_BUTTON` opens its colours.
- **Bar:** `PC_menubar.fng` lies over every screen that has an object `DisplayMenuBar` (0x4f7f60). Objects called `back_tag`, `next_tag`, `quit_tag`, `customize_tag`, `stock_tag` and so on choose its entries (0x4f8000, 0x4e6ac0). Clicks: 0x4e7320. This is the way back by mouse, no package answers to the right button. While a question is open only BACK and NEXT work (0x4e7600; there QUIT stays active, but it would only ask again).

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

Hidden runs (`NFSU_BACKGROUND`, `-background`), watched ones (`-showcase`), the autopilot, `-autodrive` and `-keys` ignore the real mouse. `-keys mouse:X:Y,click:X:Y` moves and clicks in points of the menu screen, 640 x 480 with the origin in the middle, through the same path as a real mouse.

## Open

- Turning the car in the garage with the mouse (message 0x4b0c38ff) and the help texts at the pointer (0x41e670) are not built.
- The mouse wheel (0x7064ac) does nothing in our menus.

## Tests

`menu_mouse_pixels` (every pixel at five sizes and borders leads to the point drawn there), `menu_mouse_window_state`, `menu_mouse_main_menu_and_options`, `menu_mouse_trax`, `menu_mouse_profiles`, `menu_mouse_save_games`, `menu_mouse_garage`, `menu_mouse_race_map`, `menu_mouse_reward`, `menu_mouse_race_options`, `menu_mouse_pause`, `menu_mouse_results`; on macOS and Linux also `window_hidden_runs_ignore_the_mouse`.
