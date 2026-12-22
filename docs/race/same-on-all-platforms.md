# The race runs the same on Windows and macOS

A race on macOS (arm64) is bit for bit the race on Windows (x86): same positions, resets, finish times and style points (NFS-4047). Before that the AI on track 1102 was reset at other places on the Mac, and `style_race_sim` failed there.

## Cause

The runtime of macOS rounds `sin`, `cos`, `tan`, `atan2` and `asin` for `float` differently from the one of Windows. Measured over 4 million random arguments each:

| Function | macOS runtime differs from Windows | `core/sim_math.h` differs from Windows |
|---|---|---|
| `sin` | 57,514 | 0 |
| `cos` | 47,172 | 0 |
| `atan2` | 232,129 | 0 |
| `asin` | 62,573 | 0 |
| `tan` | about 273,500 | 4, there Windows is the one that rounds wrong |
| `hypot`, `sqrt`, `fmod` | 0 | 0 |

It is always the last bit. On 1102 the first car differed after 165 steps (2.75 s) in the eighth digit of its speed. Later such a bit decides whether a car touches a wall.

`-ffp-contract=off` was already set, and the order of evaluation, the random numbers and the clocks were not involved.

## Rules

- `engine/game`, `engine/physics` and `engine/autopilot` take angle functions from `engine/core/sim_math.h` (`sim::sin`, `sim::atan2`, ...), never from `std::`. The test `sim_math_used_by_the_simulation` searches the sources for it.
- Windows keeps `sin`, `cos`, `atan2` and `asin` of its runtime, they already give the correctly rounded float. The own `atan2` must not run there: Direct3D sets the x87 unit to 24 bits, and MSVC computes parts of the double expression on it.
- Windows is only the same while the x87 unit is at 24 bits, as in the game. Tests that compare races set it with `Fpu24`. With 53 bits the Windows build drives a slightly different race.

## Tests

- `sim_math_same_bits_everywhere`: hash over 300,000 results per function, with 24 and 53 bits. Needs no game data, so the CI runs it.
- `race_same_everywhere`: hash over position, speed, direction and times of all cars in every step, on 1102 (both directions, and with traffic) and 1001. A change of the driving physics or the AI changes these numbers: take the new ones from the output, and they have to be the same on both systems.
- `NFSU_TEST_STATE_TRACE=<folder>` writes every step of these races to text files. Compare the files of two machines to find the first step that differs.

Checked on 2026-12-22: all 32 lines of `race_ai_finish_all_tracks` and the result of `style_race_sim` are the same on both systems, and on Windows the races of `race_same_everywhere` are unchanged from before.
