# The train on 14th and Vine Construction

A freight train crosses the drag strip of track 1201 shortly before the finish, timed to meet the player. This page says how the original does it. Addresses are those of `Speed.exe` 1.4, read in the disassembly and in Caliko06's decompilation (read only), numbers are measured in the game files. **The engine does not draw or move it yet**; `DragRace::impact` already knows a hit by it (`CrashInto::Train`, [module-drag.md](module-drag.md) section 5).

## Which tracks

Only 1201, forwards. Eight tracks (1201, 1206, 1210, 1214, 1301 to 1304) carry the same train in their object list, but it stands still until a trigger starts it:

- Triggers are spheres in chunk 0x36003 of `TRACKB<id>.lzc`, 32 bytes each: +4 kind, +0xc bits of the race directions, +0x10 centre, +0x1c radius (query 0x58e2e0). Kind 0x10006 is the train.
- 1201 has it on the road, 1583 m along the route, radius 100 m.
- 1210 has a copy 304 m beside the road with radius 6 m, so nobody reaches it. The other six have none.
- The sound object of the train runs only while the race is on and the track is 1201 (0x5348e0).

## Parts

Chunk 0x3b300 holds one `TrainEngine` and five `TrainCar`, 0xa0 bytes each:

| Offset | Meaning |
|---|---|
| +0 | class, `string_hash` of the name |
| +4 | name of the object, `XO_Train_EngineA_1b_3001` for the engine |
| +8 | collision shape, `ZCV_Train_EngineA` or `ZCV_Train_FlatbedA` (container 0x80034020 of the same file) |
| +0x10 | matrix, the same for all six |
| +0x50 | model, three detail levels, always the same: 0x3f4981ea engine, 0x53419f46 car, both in `STREAML1RB.BUN` |
| +0x6c | sound, `TrainSoundObject` |
| +0x80, +0x84 | clips for place and rotation |
| +0x94 | speed of the clip, 0.32 |
| +0x98 | 0xa0: stands still at first (0x80), stops at the end (0x20) |

## The way

- The clips are `XO_Train_FlatbedA_1b_3001_t` and `_q` in chunk 0xe34010 of `Global/InGameB.lzc`: 100 frames, packings 20 and 17.
- A frame gives a matrix in metres that is multiplied with the matrix of the object (0x57a070).
- **The 8 bit steps inside a block add up**, each one counts from the frame before it (0x62e257, 0x63185d). Taken as distances to the start of the block, the train jerks forwards every eight frames.
- 30 frames per second times 0.32, so 9.6 frames per second and a little over ten seconds for the whole way (0x47b290). The train drives between 21 and 43 m/s, about 25 m/s at the road.
- It comes from ahead on the right of the route, turns, and crosses the road at about frame 48, 1677 m along the route and some 50 m before the finish line.
- The six parts follow each other on the same way, six frames apart: the cars start in the frames 0, 6, 12, 18 and 24, the engine in 30 (0x57bdd0, 0x57bf90, step 0x6b5c10).

## When it starts

As long as a player's car is inside the sphere, the case 0x10006 of 0x4281e0 works out in every step:

- **Distance** along the route to the point where the train is in frame 52 (0x6b5c14).
- **Time** to get there with the speed and acceleration of the moment (0x4570d0).
- **Lead**: 1.2 s in the lane next to the middle, 0.15 s more for each lane further out (0x6b7bb8, 0x6b7bbc).

The train starts when the time is no longer than the lead, or when less than 50 m are left (0x6b7bc0). Until then the time still to wait is stored at the train for the drivers of the opponents.

The engine needs just under two seconds from its first frame to the road. So a car that keeps its speed gets there at about the same time as the engine, and a small loss of speed decides between a jump in front of it and a hit (worked out from the numbers, not seen in the original).

## Opponents

Two links of the road network (chunk 0x34122, kind 9) name `TrainEngine` at +0x10 and the frames 45 and 56 at +0x18 and +0x1c. 0x454a20 closes such a link for a driver who would arrive while the train is between these frames.

## Contact

The parts have body type 4. In a drag race a hit totals the car from an impulse of 15 on, see [module-drag.md](module-drag.md) section 5.

## Open

- What a hit does outside drag races. 1201 is a drag track, so it may never happen (guess).
- The sound file of `TrainSoundObject`.
- Comparison with footage of the original.
