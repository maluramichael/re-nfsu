# People at the start line

Every race starts in front of a crowd, with a flag girl or flag boy on the line. This page says where the original keeps these people and what of it is built. Addresses are those of `Speed.exe` 1.4. Facts were read in the disassembly and in Caliko06's decompilation (`census/ghidra/decomp_*.c`, read only) and checked against the game files; what is a guess says so.

| File | |
|---|---|
| `engine/assets/eagl_object.*` | EA's animation objects (ELF): `.data` and symbols |
| `engine/assets/skeleton.*` | skeletons, bone matrices of a pose |
| `engine/assets/animation_clip.*`, `clip_codecs.*` | animation banks and the packings of their keys |
| `engine/assets/race_scenes.*` | start scenes: lists, times, figures |
| `engine/scene/crowd.*` | picks a scene, moves its people |
| `engine/scene/city_figures.cpp` | light and drawing, called from `City::draw` |
| `app/race_crowd.cpp` | puts the crowd into a race |

Tests: `tests/test_crowd.cpp`, and `broken_animation_files` in `tests/test_broken_files.cpp`.

## Start scenes

The people are no scenery: no slot of a city section names a `CROWD_*` or `FLAG_*` model. They belong to the scenes that play at the start and the end of a race. Each scene is block 23xx of `STREAM<region>.BUN` (models, textures, clips, camera) plus its figures in `TRACKB<id>.lzc`.

- **Head**, chunk 0x34035 in the block (loader 0x47b890): +4 id, +0x60 0 = start, 1 = end, +0x64 length in frames of 1/30 s, +0x68 frame in which the race is on, +0x6c frame in which the countdown starts, +0x7c name ("Guiding Cars").
- **Lists**, chunk 0x34036 in `INGAMEB.BUN`: twelve lengths, twelve pointers, then the ids.
- **Choice** 0x47bb10: a random scene of one list. The list depends on the number of cars and the player's place on the grid (`start_scene_list`), a player alone gets list 9, lists 10 and 11 are won and lost endings. Split screen takes a scene that is in the lists of both players. Special cases for online games and for drag races in split screen are not read; they use the same lists here.
- **Figures**, chunk 0x3b300 (loader 0x5787e0), 0xa0 bytes each: +0xc scene, +0x10 matrix, +0x50 model (three detail levels, always the same), +0x5c model for the reflection on the road or 0, +0x8c clip, +0x90 skeleton, +0x94 speed (0 = 1). The names are `string_hash` values.
- **Place** (0x47cac0, 0x47cb50): the origin is the marker `ForwardStartLine` or `BackwardStartLine`, put on the ground. Its angle lies a quarter turn right of the driving direction, so y of the scene points ahead.
- **Life**: launched with the scene (0x578880), removed when its frames are over (0x47f150), about eight seconds after the countdown started.

This engine has no start camera and begins with the countdown. The crowd therefore starts in the frame of +0x6c. That fits: the flag girl drops her arms when the race starts. The choice uses the seed of the race but no random number of the simulation, so races stay the same bit for bit.

## Skeletons and clips

Skeletons are chunk 0xe34009 in `INGAMEB.BUN` (0x5a4de0), animation banks chunk 0xe34010 in the scene blocks (0x47af20). Both are 32 bit ELF object files, 16 byte aligned. The symbol `__Skeleton:::Bip02` or `__AnimationBank:::bank` names the start in `.data`. Pointers in the data are offsets into `.data`.

**Skeleton**: +8 number of bones, from +0x10 on 0x70 bytes per bone: scale, parent, rotation as quaternion (x, y, z, w), translation in centimetres. A parent comes before its children. Bip01 and Bip04 to Bip07 (flag girls and boys) have 35 bones, Bip02 (men) and Bip03 (women) 24.

**Pose**: twelve floats per bone (`pose_channel`). 0x628b30 turns it into matrices, row vectors, child times parent. 0x47b3d0 multiplies the inverse of the rest pose in front. The program has these inverses as tables (0x6fc5f8 to 0x6ff4f8). They equal the inverse of the rest pose in the file (difference below 0.001), so they are computed here instead of copied. Two exceptions: the neck of Bip01 (0.2 in the rotation, 0.3 m) and the feet of Bip02 (0.14, 0.02 m). No fault is visible from this.

**Bank**: +4 number of clips, +0xc list of clips, +0x10 list of names. The clips of the people are combinations (type 15: +8 parts, +0xa frames, +0xc parts), whose parts all write into one pose, in metres. A key belongs to each frame. Types (factory 0x627b90):

| Type | What | Keys |
|---|---|---|
| 11 (0x629f40) | rotations of the flag girls and boys | first value, then steps of 8 bits: smallest step + unit * step |
| 17 (0x6315f0) | rotations of the crowd | x, y, z with 16 bits, w follows from them, its sign is the lowest bit of x |
| 20 (0x62df90) | translations | 16 bits between smallest value and range |
| 21 (0x62cb50) | single channels | like 20 |

Types 17, 20 and 21 cut the keys into blocks of `1 << shift`: one key with 16 bits, the others with 8 bits as step from the key before. The steps add up (0x63185d, 0x62e257, 0x62cb50). Channels that stand still follow behind with one value. Between two frames the values are blended in a straight line, rotations are brought back to length 1. The program also knows lists of key times and steps of 4 and 16 bits, no clip of the people has them.

**Speed** (0x47b290): 30 frames per second, times the speed of the figure, times 0.5 (0x6cc7dc, set in 0x579750 for a clip with a skeleton). The clips repeat. The original falls back to frame 0 at the end, here the rest is carried over, so a repeat does not depend on the frame rate.

## Drawing

- **Bones**: a draw group brings a list of 16 bones at +0x21 (0x4102f0). The bone indices of the vertices count in this list. `worldbone` weights three bones.
- **Light** (0x591e40, 0x5437f0 to 0x542e40): the same as for the cars, seven lights that turn with the camera and the street lamps nearby, taken at the hip (bone 1) and turned into the space of the figure. The local eye position belongs to the hip as well.
- **Material** (0x40fae0): `DiffuseMin` and `DiffuseRange` come from the material of the group, `SKIN`, `HAIR`, `CLOTHES` or `LEATHER` in `GLOBALB.BUN`.
- **Views** (0x592100): player view, mirror and the reflection on the road, there with the model of +0x5c and mirrored like the scenery. Not in the environment map of the cars. The shadows of the headlights in the enhanced look leave the people out.

## Open

- The camera of the start scene and the way the cars roll to the line.
- The scenes at the end of a race (lists 10 and 11, origin at the finish line, turned by half a turn).
- Whether the original adds the height of the ground for each figure: the flag +0x71 of 0x579c00 is 0 in the constructor, so the height of the line counts for all.
