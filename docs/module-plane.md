# The plane at Terminal

On track 1004 a plane takes off beside the road when the first car reaches the airport, and crosses the sky ahead of the player. This page says how the original does it. Addresses are those of `Speed.exe` 1.4, read in the disassembly, numbers are measured in the game files. In the engine: `engine/assets/plane` (reader), `engine/game/plane` (start and way), `race_simulation_plane.cpp`, `City::collect_moving` (picture), `engine/audio/special_streams` (sound). The reader of objects, clips and spheres is shared with [the train](module-train.md): `engine/assets/moving_object`.

## Which tracks

Only 1004. Sixteen tracks (1001 to 1008, 1102 to 1109) carry the plane in their object list, all at the same place, but only 1004 has the trigger. On the others it waits under the ground for the whole race.

The trigger is a sphere of kind 0x10009 in chunk 0x36003, at (2320, 153, 58) with a radius of 65 m. It counts in both directions.

## The object

One record `XO_PlaneA_1b_01` in chunk 0x3b300, laid out as in [module-train.md](module-train.md#parts):

- **No collision**: the shape at +8 is 0, so the plane touches no car.
- **Model** `XO_PLANEA_1B_00` in `STREAML1RA.BUN`, about 49 m wide and 40 m long.
- **Speed** at +0x94 is 0, which means 1 (0x579750): 30 frames per second.
- **Flags** at +0x98 are 0xa0: it stands at first (0x80) and stops at the end (0x20).

## The flight

The clips are `XO_PlaneA_1b_01_t` with 198 frames and `XO_PlaneA_1b_01_q` with a single one, the nose about 8.5 degrees up.

| Frame | What happens |
|---|---|
| 0 | it stands at a height of 12 m, the road there is at about 58 m |
| 1 to 4 | it jumps up by 66 m |
| 4 to 139 | it flies about 370 m at about 80 m/s and climbs from 78 to 105 m |
| 140 to 149 | it drops under the ground and returns to its start |
| 149 to 197 | it stands there |

## When it starts

- 0x420eed calls 0x4281e0 for every car within 100 m of a player (0x6b7c50). The case 0x10009 does not ask whose car it is, so **an opponent or a traffic car near the player starts it as well**.
- It only takes the flag 0x80 away. Nothing sets it again before the race restarts, so **the plane flies once per race**, not once per lap.

## Sound

Group 4 of `STRM_SpecialStream_MB.ast`, three times the same recording of 14 s, see [module-audio.md](module-audio.md#special-streams).

- Only on 1004, and not in drag races, drift races or the third kind of 0x78a346 (0x534730).
- It starts when the listener is within 150 m of the plane (0x6f4788), **also while the plane stands**. A car on the road gets this near a little before it enters the sphere, so the sound begins shortly before the flight.
- It is heard from the plane: full up to 80 m, silent at 200 m, the same in all directions (0x6f4768).
- It starts once while in reach, and again only after the listener was out of reach and no voice plays it any more (0x5381ca). So it can be heard in later laps, without a plane in the sky.

## Compared with the original

A [recording of the original](https://www.youtube.com/watch?v=lSx5rpklIxM) shows the plane in the first lap, small above the trees, just after the foot bridge behind the terminal. In ours it is in the same place when a car ahead of the player starts it. Without cars ahead the player starts it, and it passes large over the road. The sound has not been compared with a recording.

Tests (`tests/test_plane.cpp`): `plane_data`, `plane_flies_once`, `plane_stands_without_trigger`, `plane_sound_in_a_race`, `plane_sound_once_in_reach`, `plane_sound_volume`.
