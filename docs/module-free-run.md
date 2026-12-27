# Free run

FREE RUN of the quick race: alone on a circuit, with traffic, without an end. The menu says "Learn the tracks and practice setting hot laps". Read in the disassembly of Speed.exe 1.4 (US); addresses of data are those of that file.

## Start

Menu: QUICK RACE, FREE RUN, car, track, options ([quick-race.md](frontend/quick-race.md)). The list has every track with mode bit 0x10 in the track table, which are the eight circuits 1001 to 1008, in both directions. Direct start: `nfsu.exe -mode race -event freerun -track 1001`. The teleporter (F10) lists the same tracks as "Free run".

## Rules

| | Original | Here |
|---|---|---|
| Set-up | 0x4b5090: race kind 1 like a circuit, one player, no opponents | `RaceSetup::free_run` |
| End | lap target 0 (`[0x78a31c]`). 0x434270 keeps the 0, 0x435a17 then skips the check of the finish | `RaceConfig::free_run`, `Race::lap_target()` is 0 |
| Is it a free run? | 0x432a10: kind 1, lap target 0, `[0x78a368]` 0 | `RaceConfig::free_run` |
| Traffic | level from the options of the mode (+0x18), by the street rules below | the same, level 1 with a direct start |
| Lap display | 0x4a1874: without "/N", counts up to 99 | `HudState::free_run` |
| Lap times | current and best lap run as in a race | the same |
| Style points | not shown (0x42ea17) | not shown |
| Position | not shown, there is one driver (0x42e9e3) | not shown |

The run ends only when the player leaves it: pause, LEAVE RACE (or Backspace, as in every race here). There is no result screen.

## Street rules of the traffic

The original has two sets of rules for placing traffic. 0x421a50 chooses: it asks "is this a drag race". Older notes read it as "is this a race" and took 0x598fb0 and 0x59a2c0 for rules of the free run alone. They belong to every race without drag. This engine does the same (`TrafficSetup::street_rules`, `engine/game/traffic_street.cpp`): drag races use the drag rules of [module-traffic.md](module-traffic.md), all other races the street rules below.

| | Drag | Street |
|---|---|---|
| Start (0x598bf0) | along the route (0x5991a0), then a side street | a side street (0x598c80), then any node of the roads (0x598fb0) |
| New places (0x59ae60) | every 0.3 s, up to 22 cars | every 1.0 s, one car |
| Place on the road | 0x5999c0 | 0x59a2c0 |
| Lane (0x599660) | half of the time the lane of the player | random |

**Start on the road** (0x598fb0): up to 100 tries. A direction by chance, then one node of all roads with lanes in that direction, every node with the same chance (0x59b2c0). Traffic has to be allowed there in both directions, the start zone and the distance to other cars are kept (0x59aa60). A car without a place does not exist, on a full track one or two can be missing.

**Start in a side street** (0x598c80): a random usable spawn point, on a random node between its start node and the middle of the street (0x598f00). The distance to other cars is the straight line (0x59b130).

**New place on the road** (0x59a2c0): from the node of the player 250 m along the road in race direction. Below 24.6 m/s half of the cars come from behind instead, above that all of them while the player drives the wrong way. If the place is not free, the search goes on in steps of the spacing of the density zone. It ends 500 m ahead; the limit has a sign, so there is none against the node order. While the race runs, no place is closer than 250 m to a driver (0x59ad90). A car that is on the road already only moves if the new place is not farther from the player on the same side. It starts with the speed of the lane, at most 24.6 m/s.

When a car needs a new place, and the spawn points in front of the player, are the same in both sets.

## Differences and open points

- The walk along the road uses the branch rules of our traffic (`LanePath`). The original walks with 0x4563d0, whose choice at branches is not read completely.
- 0x598c80 picks among the spawn points inside the whole route; here every usable one counts.
- The word "Laps" stays where it is; the original moves it next to the number (0x4a18e5), as on open routes.
- The pause menu shows the same HUD rows in all race types; the original shows only split time and lap info in a free run (0x4c2230).
- `[0x78a337]` (option +0x20 of the mode, used at 0x42edb6) is not examined.

## Tests

`tests/test_free_run.cpp`: `free_run_from_menu` (key presses from the main menu to the race request), `free_run_does_not_end` (ten minutes and more laps than a race has), `free_run_hud`, `free_run_traffic` (eight tracks, both directions). `tests/test_traffic_race.cpp`: `traffic_rules_per_race` (which race uses which rules).
