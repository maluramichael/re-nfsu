# The train on 14th and Vine Construction

A freight train crosses the drag strip of track 1201 shortly before the finish, timed to meet the player. This page says how the original does it. Addresses are those of `Speed.exe` 1.4, read in the disassembly and in Caliko06's decompilation (read only), numbers are measured in the game files. In the engine: `engine/assets/train` (reader, on top of `engine/assets/moving_object`, which [the plane](module-plane.md) shares), `engine/game/train` (start, way, contact, forecast), `race_simulation_train.cpp`, `City::collect_moving` (picture), `engine/audio/special_streams`.

## Which tracks

Only 1201. Eight tracks (1201, 1206, 1210, 1214, 1301 to 1304) carry the same train in their object list, but it stands still until a trigger starts it:

- Triggers are spheres in chunk 0x36003 of `TRACKB<id>.lzc`, 32 bytes each: +4 kind, +0xc bits of the race directions, +0x10 centre, +0x1c radius (query 0x58e2e0). Kind 0x10006 is the train.
- 1201 has it on the road, 1583 m along the route, radius 100 m.
- 1210 has a copy 304 m beside the road with radius 6 m, so nobody reaches it: the train stands 18 m beside the road, seen in ours and in a [recording of the original](https://www.youtube.com/watch?v=C7DAq-JiejE). The other six have none.
- The trigger of 1201 counts in both directions (bits 1 and 2). In reverse the start line is only 57 m before the crossing. The train starts when the player is about 13 m away from it, and all cars are past before it gets there (eight races, 32 cars), so nobody notices it.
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

Behind the crossing the time is negative and nothing starts.

The engine needs about one and a half seconds from its first frame to the edge of the road. At a steady 66 m/s the lane on the far left gets through just in front of it, on the right the car is hit (`train_hits_player`). A [recording of the original](https://www.youtube.com/watch?v=a6LUQVHnH-g) shows the same: the player passes in the left lane, and 0.3 s later the engine is on the road behind the car.

## Opponents

In the original two links of the road network (chunk 0x34122) name `TrainEngine` at +0x10 and the frames 45 and 56 at +0x18 and +0x1c: the lane change from section 9 to 11 at node 14, of kind 9, and the way back, of kind 2. 0x454a20 closes a link of kind 9 for a driver who would arrive between the moment the engine is in frame 45 and the moment the last car of the train is in frame 56, so for the whole train, plus the time still to wait. It does not save them for certain: in the recording all three opponents end as "Totaled".

Ours have rules of their own (`game/drag_path`, `DragRace::best_way`):

- `Train::forecast` gives the place of every part for the next four seconds, as soon as a player is inside the sphere.
- A lane the train will close costs more from here on, so a car leaves it early.
- Who still meets the train on the best way stops before it and starts again when the road is free. Who is too near to stop stays on the gas.

The train is announced only about 95 m before the crossing. A stock Golf needs 115 m to stop from 50 m/s, so slow cars with weak brakes can still be hit: 48 of 360 in 126 races with stock cars, more often with two cars (31 of 144) than with four (17 of 216). The autopilot takes a copy of the train along on its test drives (`autopilot/drag_planner`).

## Traffic cars

A traffic car of the original does not know the train. It neither stops nor turns off, it is hit:

- **Links:** 0x454a20 has two callers, and both belong to racing drivers: the filter for links at 0x462840 and the goal 0x13 (0x454c90), which only the strategies of the racers create (0x44d8b0, 0x44dd30). The strategies of the traffic are 0x44e020 and 0x44e140, chosen at 0x583235. The filter of the traffic is 0x583bb0. It reads the rule at +0xc instead of the kind at +0xb, and both links of the train have rule 7 there: never follow.
- **Obstacles:** a traffic car brakes for what stands in its list of neighbours (built by 0x57a910, asked by 0x453920). An object of the scene gets into it only if its record in chunk 0x3b300 has a value at +0x74 (0x57825b). That is 0 for all six parts of the train.
- **Contact:** the crash state counts for every car that meets a body of type 4 (0x465d00, 0x4663d0), so for traffic too.

Ours: `Traffic::collide(const Train&)`. A car that touches a part gets its physics, as after a hit by a racer.

It hardly ever comes to that. No node of the sections 9 to 13, the roads over the rails, allows traffic (+0x84), and the lanes of the traffic (sections 20 to 25) end 280 m before them. In 36 races (both directions, traffic 1 to 3, six seeds each) no traffic car came nearer to the running train than 119 m. The test `train_hits_traffic` puts the cars on the road over the rails itself.

## Contact

The parts have body type 4. In a drag race a hit totals the car from an impulse of 15 on, see [module-drag.md](module-drag.md) section 5. From 30 on the car goes into the crash state in every kind of race (0x4663d0), nothing more happens outside of drag races.

The contact is worked out like one with a body that does not give way, with the speed of the train taken off. That the train is not slowed down at all is a guess.

## Sound

- 0x538235 starts it once per race, on track 1201 only: group 3 of `SNDSTREAMS/STRM_SpecialStream_MB.ast`. The streams 9 to 11 are three times the same recording, 18 seconds that rise and fade.
- It starts when the listener is within 100 m of the engine (0x6f4500) and is then heard from the engine with the reach 0x6f46c0: full up to 80 m and silent at 300 m in front, 80 to 200 m beside, 20 to 100 m behind.
- **Volume of the group**: full. The bank is loaded with nine groups of three streams (0x51eb3f), their sizes at 0x6f6b48 and their volumes at 0x6f6fa8. Groups 0, 1 and 3 have 32767, the others 23169. 0x539b70 takes the volume when the stream starts, 0x539ac0 multiplies it with the distance in every step.
- **Mixer class**: stream 4, a class of its own for this bank (0x53d7b0). In a drag race it is at full level, 31500 of 32767 under nitrous and 32500 at high speed or standing. The slider of the music does not act on it. See [module-audio.md](module-audio/music.md#level-of-the-whole-mix).

The other recordings of the bank: [module-audio.md](module-audio.md#special-streams).
