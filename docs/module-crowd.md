# Scenes before and after a race: people, camera and cars

Every race starts in front of a crowd, with a flag girl or flag boy on the line. Before the countdown a camera moves around the line while the cars roll to their places. After the race the cars and the people stand at the finish line, behind the pages with the result. This page says where the original keeps these scenes and what of them is built. Addresses are those of `Speed.exe` 1.4. Facts were read in the disassembly and in Caliko06's decompilation (`census/ghidra/decomp_*.c`, read only) and checked against the game files; what is a guess says so.

| File | |
|---|---|
| `engine/assets/eagl_object.*` | EA's animation objects (ELF): `.data` and symbols |
| `engine/assets/skeleton.*` | skeletons, bone matrices of a pose |
| `engine/assets/animation_clip.*`, `clip_codecs.*` | animation banks and the packings of their keys |
| `engine/assets/race_scenes.*` | scenes: lists, times, figures |
| `engine/scene/crowd.*` | picks a scene, moves its people |
| `engine/scene/scene_playback.*` | camera and cars of a scene |
| `engine/scene/city_figures.cpp` | light and drawing, called from `City::draw` |
| `app/race_crowd.cpp`, `app/race_start_scene.cpp`, `app/race_end_scene.cpp` | put crowd and scenes into a race |

Tests: `tests/test_crowd.cpp`, `tests/test_start_scene.cpp`, `tests/test_start_scene_posix.cpp`, and `broken_animation_files` in `tests/test_broken_files.cpp`.

## The scenes

The people are no scenery: no slot of a city section names a `CROWD_*` or `FLAG_*` model. They belong to the scenes that play at the start and the end of a race. Each scene is block 23xx of `STREAM<region>.BUN` (models, textures, clips, camera) plus its figures in `TRACKB<id>.lzc`.

- **Head**, chunk 0x34035 in the block (loader 0x47b890): +4 id, +8 number of camera cuts (at most 5), +0x20, +0x34 and +0x48 per cut the hash of its clips for translation, rotation and lens, +0x60 0 = start, 1 = end, +0x64 length in frames of 1/30 s, +0x68 frame in which the race is on, +0x6c frame in which the countdown starts, +0x78 frame in which the camera goes on when its cuts are over (after a race), +0x7c name ("Guiding Cars").
- **Lists**, chunk 0x34036 in `INGAMEB.BUN`: twelve lengths, twelve pointers, then the ids.
- **Choice** 0x47bb10: a random scene of one list. The list depends on the number of cars and the player's place on the grid (`start_scene_list`), a player alone gets list 9. Lists 10 and 11 are for the end of a race. Split screen takes a scene that is in the lists of both players. Special cases for online games and for drag races in split screen are not read; they use the same lists here.
- **Figures**, chunk 0x3b300 (loader 0x5787e0), 0xa0 bytes each: +0xc scene, +0x10 matrix, +0x50 model (three detail levels, always the same), +0x5c model for the reflection on the road or 0, +0x8c clip, +0x90 skeleton, +0x94 speed (0 = 1). The names are `string_hash` values.
- **Place** (0x47cac0, 0x47cb50): the origin is the marker `ForwardStartLine` or `BackwardStartLine`, put on the ground. Its angle lies a quarter turn right of the driving direction, so y of the scene points ahead.
- **Life**: launched with the scene (0x578880), removed when its frames are over (0x47f150), about eight seconds after the countdown started.

The crowd plays from frame 0 when the scene is shown, otherwise from the frame of +0x6c. The flag girl drops her arms when the race starts. The choice uses the seed of the race but no random number of the simulation, so races stay the same bit for bit.

**Countdown** (0x47ef00): it lasts (+0x68 - +0x6c) / 30 s, a third per digit. That is 1.7 s (2331 and 2332, alone on the grid) to 5.1 s (2305). Scene 2338, whose countdown starts with frame 0, gives 2.5 s. Races between games, with `-autodrive` or `-autopilot`, and hidden or repeatable runs take 0.9 s per digit, so they stay the same. In hidden runs `-start-scene on` brings the length of the scene. The scene is therefore chosen before the simulation is set up (`RaceSetup::countdown_step`).

## Camera and cars

Both hang on bone 1 of the skeleton `ROOT`. Its matrix times the place of the scene gives the matrix in the world.

- **Camera** (mover type 0x16: constructor 0x48e210, picture 0x48e490, next cut 0x48e7b0, list 0x47c020): the cuts play one after the other at 30 frames per second and end with the countdown (+0x6c). Eye = row 3, view against row 2, up = row 1. The height of the eye counts from the ground below the camera. The original goes 0.03 (0x6b6f78) of the way to the new ground height per picture. Here it is 0.03 per 1/60 s, so that the picture does not depend on the frame rate; the 60 are a guess.
- **Lens**: the x scale of bone 1 is a focal length in mm. The horizontal field is 2 * atan(36.01 / (2 * f)) (0x6b6f74), for f above 1.
- **Cars** (loaded 0x47c310, per picture 0x47c580): `ZPM_Car1` to `ZPM_Car4`, the number is the place on the grid (0x47c160). They play at 15 frames per second. The car stands on the ground with the heading of row 0. The front wheels point where the car heads one second later (0x6b7054), the wheels turn with the way.
- **End** (0x47c9e0): the cars go to their places on the grid, the chase camera comes with a cut. The clips end up to 1.2 m beside the grid (test `start_scene_cars_reach_the_grid`), so the cars jump by that much, as in the original.
- **Skip** (0x4959b2, message `PAD_START`): the countdown starts at once, the people jump to its frame (0x47f310). Here Enter, Space and the pause key or button skip.
- **Engines**: the computer's cars rev up until shortly before GO ([module-audio.md](module-audio/driving.md#revs-before-the-start)).
- The car the camera is in is not drawn (0x472950). The race display is hidden (0x42e620). In split screen there is one picture for both players.

Scene 2338 ("DDay start") has no part before the countdown.

While the scene runs, the simulation stands still and stand-ins of the cars drive. The race after it is therefore the same bit for bit, with the scene, without it and when it is skipped (test `start_scene_same_race_in_the_program`).

`start_scene` in `nfsu.ini`, `-start-scene on|off`, "Start scene" in the launcher and in the F10 menu. Without `-start-scene on` it does not play in races between games, with `-autodrive` or `-autopilot`, and in hidden or repeatable runs (`-shot`, `-quit`, `-fixed-dt`). A race between games never shows it.

Own rules: Escape pauses at once. The original remembers the pause and opens it when the countdown starts.

## After the race

Race state 8 of the original (entered in 0x423f20, handler 0x424160) shows a scene behind the pages after the race. The scene object is 0x47f680, its picture 0x47f8c0. It stays until the player leaves.

- **Choice** (0x47bed0): a random scene of list 10 if the player came in first (+0xc of the race status is 1), otherwise of list 11. Some races have a fixed scene (set at 0x68a7b0 to 0x68a7f0):

| Race | Scene |
|---|---|
| split screen | 2322 |
| one car on the track, so every drift race | 2322 won, 2326 lost |
| track 1104 | 2322 won, 2323 lost |

- **Won alone** (0x47bf1c): the word at 0x777cc0 is the place in the first row of the result table (rows of 0x15c bytes, the player first, count at +0xae0). 0x4ab900 builds the table when state 8 begins (called at 0x423f56, rows filled at 0x4ad210 and 0x4acd20). The place is that of the racer record (+0xa), for one car always 1, so a time trial shows 2322 even when the limit was missed. In a drift it is the place on the score board after the last lap (0x4acfd0). Caliko06's decompilation has the same word at 0x777cd0, its data lie 0x10 higher.
- **Place**: a circuit uses the marker of its start line, an open route `ForwardFinishLine` or `BackwardFinishLine` (0x47cac0). The scene is turned by half a turn (0x47cb50), so its y points against the driving direction.
- **Cars** (0x47c160): `ZPM_Car1` to `ZPM_Car4` go to the cars in the order of the result. A single player always gets `ZPM_Car1`, the cars that were faster move down by one. Afterwards a car stays where its clip ends. A car without a clip for place and heading stays where it was when the race ended (0x47c310): in 2325 and 2326 everybody but the player, in 2320 and 2321 one car. Cars that were knocked out are there as well: 0x47c160 gives every car of the race a clip by its place and 0x47c310 loads them, neither tests the state of a car.
- **Camera**: one cut. At its end the original goes on from frame +0x78. In 2321 and 2323 that is frame 249 of 551, in the others the last one. From there on the camera moves less than 2 mm, so here it stays on the last picture.
- **People**: they play from frame 0 and have no end.
- **Traffic** is hidden in the scenes before and after a race (0x59b710).
- **Sound**: the sounds of engine and exhaust (0x526aa0), tyres (0x527c60), turbo (0x5283f0) and road noise (0x52a780) set their volume to 0 while the race state ([0x7361e8], set at 0x421b10) is 8. State 8 does not pause the sound (0x51ee20 is not called) and the sounds of the city have no such test, so the city is heard behind the pages, with the camera of the scene as listener. Here the other sounds of the car are silent too (own rule: nothing in the standing scene sets them off).

The simulation stands still behind the pages and stand-ins of the cars take part, so the race is not touched. A race between games shows no such scene, because the others may still be driving (own rule).

Tests: `crowd_all_end_scenes`, `crowd_end_scene_choice`, `end_scene_all_cameras`.

## Skeletons and clips

Skeletons are chunk 0xe34009 in `INGAMEB.BUN` (0x5a4de0), animation banks chunk 0xe34010 in the scene blocks (0x47af20). Both are 32 bit ELF object files, 16 byte aligned. The symbol `__Skeleton:::Bip02` or `__AnimationBank:::bank` names the start in `.data`. Pointers in the data are offsets into `.data`.

**Skeleton**: +8 number of bones, from +0x10 on 0x70 bytes per bone: scale, parent, rotation as quaternion (x, y, z, w), translation in centimetres. A parent comes before its children. Bip01 and Bip04 to Bip07 (flag girls and boys) have 35 bones, Bip02 (men) and Bip03 (women) 24.

**Pose**: twelve floats per bone (`pose_channel`). 0x628b30 turns it into matrices, row vectors, child times parent. 0x47b3d0 multiplies the inverse of the rest pose in front. The program has these inverses as tables (0x6fc5f8 to 0x6ff4f8). They equal the inverse of the rest pose in the file (difference below 0.001), so they are computed here instead of copied. Two exceptions: the neck of Bip01 (0.2 in the rotation, 0.3 m) and the feet of Bip02 (0.14, 0.02 m). No fault is visible from this.

**Bank**: +4 number of clips, +0xc list of clips, +0x10 list of names. The clips of the scenes are combinations (type 15: +8 parts, +0xa frames, +0xc parts), whose parts all write into one pose, in metres. A key belongs to each frame. Types (factory 0x627b90):

| Type | What | Keys |
|---|---|---|
| 10 | single channels of the cars | like 11 |
| 11 (0x629f40) | rotations of the flag girls and boys (8 bits), cameras (8 bits) and cars (16 bits) | first value, then steps of 8 or 16 bits: smallest step + unit * step |
| 17 (0x6315f0) | rotations of the crowd | x, y, z with 16 bits, w follows from them, its sign is the lowest bit of x |
| 20 (0x62df90) | translations of people and cameras | 16 bits between smallest value and range |
| 21 (0x62cb50) | single channels, among them the lens | like 20 |

Types 17, 20 and 21 cut the keys into blocks of `1 << shift`: one key with 16 bits, the others with 8 bits as step from the key before. The steps add up (0x63185d, 0x62e257, 0x62cb50). Channels that stand still follow behind with one value. Between two frames the values are blended in a straight line, rotations are brought back to length 1. The program also knows lists of key times and steps of 4 bits, no clip of the scenes has them.

**Speed** (0x47b290): 30 frames per second, times the speed of the figure, times 0.5 (0x6cc7dc, set in 0x579750 for a clip with a skeleton). The clips repeat. The original falls back to frame 0 at the end, here the rest is carried over, so a repeat does not depend on the frame rate.

## Drawing

- **Bones**: a draw group brings a list of 16 bones at +0x21 (0x4102f0). The bone indices of the vertices count in this list. `worldbone` weights three bones.
- **Light** (0x591e40, 0x5437f0 to 0x542e40): the same as for the cars, seven lights that turn with the camera and the street lamps nearby, taken at the hip (bone 1) and turned into the space of the figure. The local eye position belongs to the hip as well.
- **Material** (0x40fae0): `DiffuseMin` and `DiffuseRange` come from the material of the group, `SKIN`, `HAIR`, `CLOTHES` or `LEATHER` in `GLOBALB.BUN`.
- **Views** (0x592100): player view, mirror and the reflection on the road, there with the model of +0x5c and mirrored like the scenery. Not in the environment map of the cars. The shadows of the headlights in the enhanced look leave the people out.

## Open

- Whether the original adds the height of the ground for each figure: the flag +0x71 of 0x579c00 is 0 in the constructor, so the height of the line counts for all.
