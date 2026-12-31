# Loading screen

The page `PC_Loading.fng` (`Global/GLOBALB.BUN`) stands on the screen while the game loads: before the main menu, before a race and when a race is taken down. Before a race it shows a tip with a picture. Read in the disassembly of Speed.exe 1.4 and in the package; not compared with the running original.

Code: `engine/frontend/loading_tips.*` (which tip), `engine/frontend/loading_screen.*` (the page), `app/loading_page.*` (when, and drawing it). Test: `nfsu_test loading_`, with `NFSU_FRONTEND_SHOT=<folder>` it saves pictures.

## When

The page is built by 0x4dd290. It asks for a tip only in the states 2, 4 and 5 of the game flow (`[0x77a910]`).

| Moment | Original | Tip |
|---|---|---|
| before the front end | 0x448b10, state 1 | no |
| from the menu into a race | 0x449250, state 4 | yes |
| a race is taken down | 0x449a10, state 7 | no |
| the race starts again | 0x422f8d, state 6 | no |

The next stage of a tournament follows a race that is taken down, so the page is already there and stays without a tip.

re-nfsu draws the page once in `first_mode` and `switch_mode` (`app/main.cpp`), before the old mode is destroyed and the new one is made. That costs about 45 ms for the first page of a program run. Loading is not cut into steps, so the picture stands still until the race is ready. A film between menu and race draws no page of its own. Hidden runs, `-shot`, `-record`, `-turbo`, `-showcase` and the autopilot leave the page out. For a test, `NFSU_LOADING_SHOT=<folder>` shows it there too and saves every page as `loading_<n>.bmp`.

## The bar

It shows no progress. The script `Move` of `generic_loading_bar` jumps through four places in 1.6 seconds and starts again. In re-nfsu it stands still, on the last place, because the page is drawn only once.

## The list of actions

The package holds a list of the actions (steering, throttle, brake and so on, group `PC_config_text`), but nobody ever sees it: its script `HIDE` sets an alpha of 1 of 255 and `APPEAR` keeps it there. So a page without a tip has only the logo and the bar. The picture of the controller (0x4de0e0, `LOADING_CONTROLLER_PC`) belongs to `Loading.fng`, the page of the consoles.

## Which tip

The start of a race from the menu clears all marks and marks the tips that fit. The page takes the marked tip with the highest priority. Among equal ones the least shown wins, then the first row of the table (0x4df710). A tip over its limit does not count. The counters live in memory only: they start at 0 with the program and wrap to 0 at 255.

| Tip (texture in `Global/DYNTEX.BIN`) | Priority | Quick race (0x4df790) | Career (0x4dfa10) |
|---|---|---|---|
| `GAME_TIPS_NITROUS`, at most 8 times | 11 | the car has a higher nitrous level than any car before | the same, with a counter of its own |
| `GAME_TIPS_SAM_TRIAL` | 10 | | Samantha's event, if it is a sprint |
| `GAME_TIPS_JUNK_TRIAL` | 10 | | T.J.'s event |
| `GAME_TIPS_KNOCKOUT` | 10 | lap knockout | knockout |
| `GAME_TIPS_TOURNAMENTS` | 10 | several tracks | tournament |
| `GAME_TIPS_NEW_MODES`, `GAME_TIPS_DRIFT_SCORING` | 9 | drift | drift |
| `GAME_TIPS_NEW_MODES`, `GAME_TIPS_DRAG_STEERING` | 9 | drag | drag |
| `GAME_TIPS_RANKINGS` | 2 | | event 6 is won |
| `GAME_TIPS_CUSTOMIZE` | 2 | | event 5 is won |
| `GAME_TIPS_REPUTATION`, `_VINYL`, `_PARTS_PAINT`, `_CUSTOMIZE_HUD`, `_STABILITY_CONTROL` | 2 | always | always |

- The drag tip shows the text for the keyboard, not the one of its row (0x4de070).
- The first race of the career marks only a tip without a picture (0x4dfd70). It touches objects of `Loading.fng` only, so the PC page shows none.
- The tip on the garage has one more condition in the original, a byte of the career at +0x1386. Nothing was found that sets it, so re-nfsu leaves it out.
- A race over the network counts as a quick race (0x4b5d91).
- Not built: seven of the 22 rows. The one of the first race, three that are never marked, and three that are marked after a race (0x4dfdc0), when no page asks for a tip.
