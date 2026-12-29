# Street props

Signs, bins, benches, barriers and gates that a car can knock over. The game calls them smokeables. Read from `Speed.exe` 1.4 (addresses below) and from the notes of Caliko06 (`docs/re/props.md`), written new.

| File | |
|---|---|
| `engine/assets/street_props` | class table and places of a track |
| `engine/assets/collision_shape` | collision shapes (`0x80034020`), also used for the cars |
| `engine/physics/prop_body` | one prop as a rigid body |
| `engine/physics/vehicle_props.cpp` | car against prop |
| `engine/physics/prop_contacts.cpp` | prop against the track and against other props |
| `engine/physics/body_touch` | where and when two moving hulls touched in a step |
| `engine/game/street_props` | which props are awake, lie or are gone |
| `engine/scene/city_props.cpp` | draws moved props at their new place |
| `engine/audio/prop_hit_sounds` | the sound of a hit, by kind of prop |
| `engine/fx/car_effects` | splinters at the hit, by surface of the prop |

## Data

`Tracks/TRACKB<id>.lzc`, loader `0x5952a0`. The rows start at the next multiple of 16.

- `0x34026`: classes, 0x100 bytes each. 77 on most city tracks. The fields in use are named with their offsets in `street_props.h`: mass in tonnes, inertia, centre of mass, life time, release limit, restitution, friction, surface, kind of sound.
- `0x34027`: places, 0x70 bytes each: class key, scenery section and index of the placement in it, box, matrix. 4914 places on 31 tracks, 0 to 445 per track.
- A key can appear twice in the class table, the first row counts (`0x5962e0`).
- 51 places name a class that is not in the table (21 of them on the city tracks). The game does not draw them (`0x445b00`), and neither do we.
- The emitter lists of the classes are empty in the PC version.

## What happens in a race

1. **Waking.** A prop has no physics until a car reaches its box (`0x469580`). At most 32 are awake (`0x595bf0`). One that was only close to a car and not hit goes back after 2 s.
2. **Holding.** A class with a release limit stands like a post while the part of the impulse along the normal, or the turning moment of that part, stays below the limit (`0x597980`). Friction does not count, it is added afterwards (`0x46bfe2`). Above the limit the prop comes loose. Both bodies get the share limit / value of normal part and friction, and the foot of the prop pushes back with the same share of the normal part (`0x597a89`), so this part turns the prop but hardly moves it. The rest of the contact is calculated against the loose body, with the velocities from before the hit: they only change after the last pass (`0x46b5e0`). Most limits are so low that only a rolling car stops there. The turning moment is not taken about the centre of mass: the arm is the contact from the centre of mass plus the centre of mass of the class (`+0xb0`), which stays in model axes (`0x5979bd`), and the foot is minus that vector (`0x597aa3`). For an upright sign this is its foot, so a hit high up breaks it more easily. For a turned gate it can be 3.7 m beside the foot (`ZCS_ParkgateA`, `ZCS_GateKnockA`). This oddity of the original is kept.
3. **Impulse.** `0x46bae0`, as between two cars. For its size the inertia of the prop stays in model axes while arm and normal are in the world (`0x46ba50`), another oddity that is kept. Restitution and friction are the larger value of the two bodies. While the prop still stands, an upright car has friction 0.1 instead (module-dynamics.md, "Sliding along something that does not give way"). If the prop leans on a wall, the car gets a quarter of the upward part.
4. **Flying.** Steps of at most 0.01 s (`0x597420`), gravity 9.8, spin and rest damping as for the car.
5. **Track.** The whole hull meets every polygon it reaches, at most 48 (`0x469810`). A polygon counts as a body: its face and 1 m behind it (`0x46a440`). The push goes along the normal of the polygon.
6. **Other props.** Every loose prop looks for the bodies its box reaches (`0x420380`, `0x469580`) and wakes sleeping props on the way. A prop with a release limit holds against it as against a car.
7. **Air drag.** Two models (`0x98c6023c`, `0x8ac70e76`) are held back by 0.01 * v * v (`0x597390`, factor `0x6ef288`).
8. **Coming to rest.** Below 2 m/s and 2 rad/s, while it touches something, it loses 5 % of its motion per step, below 0.8 it stops (`0x597fa0`, `0x597ea0`, `0x597b80`).
9. **Staying down.** In the original a prop that came loose stays where it fell for the rest of the race. The return after 2 s in `0x5977f0` asks for a release time of 0, and `0x597c90` has set it by then. It disappears when its life time is over (burning barrels: 7 s), when it falls out of the world (next section), or when fewer than 10 of the 32 bodies are free and it lies more than 300 m away, or 120 m and 15 s after the hit (`0x595750`). With fewer than 4 free, 20 m are enough.

## Out of the world

`0x595750` removes a prop when its centre plus its radius is lower than the road (`0x440a40`; the switch `0x6ef284` is 1 in the file, its other branch goes by speed and never runs). The road is the highest one up to 1 m above the centre, else any road above it. Where there is none at all, `0x440a40` returns the height of the centre itself, so the prop is not lost.

Until NFS-6940 we also gave up a prop at once when there was no road below its centre. Three of the 1240 props below stand over a crack in the collision, where the edges of two neighbouring road polygons do not meet. The original keeps them, now we do too:

| Track | Place | Class | Centre (x, y) | Crack between the polygons | Width there |
|---|---|---|---|---|---|
| 1102 | 43 | `ZCS_RWPilonA` | 2329.71, -176.21 | 1846 and 2868 | 0.04 m |
| 1105 | 162 | `CS_STREETSIGN_B` | 372.08, -1911.56 | 6705 and 6710 | 0.25 m |
| 1105 | 163 | `CS_STREETSIGN_B` | 374.89, -1911.73 | 6705 and 6710 | 0.14 m |

Nothing falls through such a crack, the hull is wider and touches the polygons on both sides.

## Numbers

Read from the code and the data section of `Speed.exe` 1.4. In a contact the larger value of the two bodies counts.

| Body | Restitution | Friction | Source |
|---|---|---|---|
| Car | 0.1 | 0.3 | `0x466900`, `0x466910` |
| Polygon without the flags 2 and 8 (road) | 0.1 | 0.6 | `0x46a910`, `0x7000d4` |
| Polygon with flag 2 or 8 (wall, ceiling) | 0.1 | 0.3 | `0x46a910`, `0x6cc7b4` |
| Prop | class +0xcc | class +0xe0 | `0x595210`, `0x595220` |

| Reference case | Value |
|---|---|
| Fall with drag, 20 kg | ends at sqrt(0.02 * 9.8 / 0.01) = 4.43 m/s, here 4.43 |
| Fall without drag, 4 s | 39.2 m/s, here 39.17 |
| A prop counts as "at a wall" | 0.3 s after the last contact (`0x7000d8`) |
| Largest push out of a polygon per search | 0.15 m (`0x6b724c`) |

All 1240 props of six tracks, thrown at 15 m/s from their places:

| | Centre of mass only (before) | Whole hull |
|---|---|---|
| Come to rest within 20 s | 1232 | 1240 |
| Lie with a corner more than 0.1 m in a wall or road | 482 | 3 |
| Fall out of the world | 3 | 0 |

## Checked against the original: a sign at 108 km/h

`CS_STREETSIGN_B` (5 kg, limit 0.2) hit by an RX7 at 29.6 m/s, 0.2 m above its foot. The machine code of `Speed.exe` 1.4 ran in a CPU emulator (Unicorn): contact `0x46bae0` with the bodies of the original, flight `0x46aa40`. It got the point, normal and velocities of each contact from our engine. The search for the contact and the road were not part of it, and neither was a run of the whole game.

| After the | Original, sign (m/s) | Here |
|---|---|---|
| first contact, the sign breaks off | 10.41, -5.03, 4.89 | 10.41, -4.99, 4.94 |
| second contact, one frame later | 12.35, -4.87, 4.97 | 12.35, -4.87, 4.97 |

| Flight | Original | Here | Here before NFS-6990 |
|---|---|---|---|
| Centre of mass rises by | 1.3 m | 1.3 m | |
| Distance until it is back at its first height | 13.6 m | 12.9 m | |
| Highest point of the foot, which swings up | | 5.3 m | 45 m |
| Distance from the place where it lies in the end | | 19 m | 176 m |

Before, the foot pushed with the hit instead of against it, and the sign left with 40 m/s. The barriers of the drag strip 1201 (`ZCS_RoadBarrierB`, 60 kg, never fixed), hit at 50 m/s, agree to about 1 percent in three contacts, for the motion of the barrier and the speed of the car. The small spin of the car differs by up to 0.02 rad/s.

## Sound and splinters

Every push that closes a contact goes through `0x465830`, which starts the sound and the particles.

- **Sound:** the class names one of 17 kinds (`+0xdc`, names at `0x6ef240`), each with one to three samples. Which kind plays what, when a hit is silent and how the strength counts: [module-audio.md, "Street props"](module-audio.md#street-props).
- **Water drum:** when it comes loose, a second sound starts next to the hit, once per drum (`0x532440`): place 4 of `ROADNOISE_00`, the same sample as for wheels on surface 14. Coming loose sets the mark +0x4c0 (`0x597920`, called at `0x597aea`, only for classes with a release limit, which every water drum has), the sound sets +0x4c8. 0x597920 also starts the emitters of the class. Their lists are empty in the PC version, so there is no water to be seen.
- **Particles:** the class names its surface (`+0xd4`), a row of the surface table `0x6ef2d0`. It wins over the surface of the car (`0x466350`). Row 5 answers to the impulse, row 6 to the speed along the prop, as for walls.
- **There are no sparks at a prop.** Wood throws one to three splinters (`XECS_WOOD_WALL`) from 15 m/s along the prop or 4 t*m/s on. Plastic and glass name a group that `GLOBALB.BUN` of the PC version does not have, metal, grates and posts name none.

## Setting

`street_props` in `nfsu.ini`, `-street-props` on the command line, "Street props" in the launcher and in the F10 menu. It takes effect with the next race.

| Value | |
|---|---|
| `original` | default, props stay down |
| `return` | our own option: a prop stands again 2 s after it came to rest |
| `off` | cars drive through them, as before |

## The test driver

The driver of the time trials (`-autodrive`, `LineDriver` in `engine/game/racing_line.*`) plans a drive in advance. It steers around the boxes of the props where there is room. When it hits one anyway, it plans the next 600 m again from where the car is. In the seven time trials of the career this costs it up to 3 s against a drive without props.

The computer drivers of a drag race (`engine/game/drag_path.*`, our own rule) have the boxes of the props in their grid and steer around them where it costs less than driving through. A prop that was knocked away stays in the grid. Before this the player's car with `-autodrive` crossed the construction site on 1201 diagonally, lost speed in the cones and was hit by the train in 8 of 60 races, now in 2. The road race drivers and the drag planner of `-autopilot` do not look ahead for props; with the autopilot the train hit none of the 60 races.

## Different from the original

- The contact with a car is searched after the step, back along the relative motion, not before it (`0x467700`).
- The track is tested in every substep of at most 0.01 s and the prop is pushed out afterwards. The original does it once per frame, at the time of impact.
- A polygon counts from its front, with 0.2 m of tolerance. The original keeps the side of the first contact (`0x46b070`).
- Against the track the inertia turns with the prop, unlike in `0x46ba50`. With several contacts per frame the oddity keeps 9 to 31 of the 1240 props below rattling for more than 20 s.
- A prop that falls where there is no road at all is removed 100 m below its place. The clean-up of the original has no end for it.
- The flag "touches something" is the one of the last step. In the original it lives on for 0.3 s after the contact.

## Tests

- `street_props_tables_all_tracks`: tables of every track.
- `street_props_knock_over`: sign, no parking sign, bin and oil barrel at 108 km/h: they fly, come to rest, stay down, or stand again with the option.
- `street_props_post_holds`: a prop below its limit stops the car.
- `street_props_arm_from_the_foot`, `street_props_arm_not_turned`: the arm of the release limit, on a sign at two heights and on a turned gate.
- `street_props_foot_pushes_back`: the part that breaks a sign off turns it and does not move it.
- `street_props_impulse_inertia_not_turned`: the oddity of `0x46ba50`, on a turned gate.
- `street_props_friction_breaks_nothing`: a car and a loose bin break the same limit straight on and sliding along at 20 m/s.
- `street_props_whole_hull`: the 1240 props of the table above.
- `street_props_out_of_the_world`: lost at once under a road, beside the map only after 100 m.
- `street_props_hit_each_other`: a bin takes a second one with it, a post holds and slows it.
- `street_props_air_drag`: the two falls of the table above.
- `street_props_in_a_race`: props fall in a race, never more than 32 awake.
- `audio_prop_hit_kinds`, `audio_prop_hit_rules`, `audio_prop_hit_voices`, `audio_prop_hit_strength`, `audio_prop_hit_water`: the sample for each kind, when a hit is silent, the five voices, the curves of the bank, the water of a drum. `audio_race_mix` plays one prop of each kind.
- `sparks_street_props`: splinters from wood, nothing from the other surfaces.
- `race_same_everywhere`: four races with props and four without. Without props the hashes are the ones from before this module.
