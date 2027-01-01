# Modul dynamics: Fahrphysik nach dem PhysicsMover von Speed.exe: opponents

Part of [module-dynamics.md](../module-dynamics.md).

## Corner and brake limits of the opponents

Read in the machine code of `Speed.exe` 1.4 (NFS-6975), implemented in `game/opponent_pace.h`. **The original has no such limits.** An opponent works out neither the curvature ahead nor a braking distance. The files of the track say how fast to drive, and the brake follows a simple controller.

**Target speed** (0x44c550)

- Every node of the road network (chunk 0x34121) has a speed in m/s for each of its five racing lines and both directions (node +0x6a, one byte). A corner has low values, and the nodes before it already go down. A byte of 0 counts as 30 m/s (0x6ccac0).
- The performance class of the car picks the line (0x44baf0), 0 is the fastest.
- Target = speed of the node, times the speed factor of the skill (table RacerAITuning in GLOBALB, record +0x14: 0.95 for skill 0, 1 from skill 5), times the raw value of the rubber band (ctx+0x4b8). Unlike the engine, which only ever gets more power, the target also goes down when the opponent leads.
- The node is not always the closest one (0x44cf30). Every 5 s (table [520]) the driver draws a shift from -(b + 1) to b nodes, with b from the skill (record +0x50: 8 for skill 0, 4 from skill 5). So a weak driver brakes too early or too late more often. The ends of a road section hold the shift.
- The strategy of a racer may set a limit on top. The one of an ordinary race sets none (0x6cc98c = 1e9).

**Pedals** (0x45fc90)

- The difference between target and speed goes through a PID controller: 0.1 for the difference, 0.02 for its mean and 0.02 for its slope, both over the last four frames. The result is added to the pedal of the frame before, throttle above 0 and brake below. The step per frame is limited, 1 at a stand down to 0.2 from about 53 m/s (0x70617c).
- The brake is only used from 2 m/s too much on (0x6b74a8). Below that the car rolls.
- With a target below 5 m/s there are only full pedals or none, with one below 2 m/s it stops.
- Once the race is 10 s old (0x6cca94), slipping tyres take a part of the pedal away (0x460100, 0x45e7b0). The slip is the speed of the rim minus the speed of the car, added up over the wheels with more than 4 m/s. A second controller over four frames gives the most the pedal may be pressed: 1 minus 0.2 for the slip, 0.02 for its mean and 0.005 for its slope on the throttle, and 0.02, 0.02 and 0.005 for locked wheels on the brake. The next frame goes on from the shortened pedal.

**In the engine**

- Opponents in street races drive by this. The player's car with `-autodrive` and the autopilot keep the limits of `AiDriver` and their own planning, except for an [over-car](#over-car-with--autodrive).
- Some actions set a target of their own instead ("Actions of the opponents"). The racing lines are in the next section.
- Own rules: only nodes less than 100 m along the route from the car count, and the limits because of traffic stay.
- Guesses: the first shift is drawn at the start of the race. The original also leaves the cut by slip out for one type of car (3) and for a flag of the racer that we take for "has finished"; neither is implemented.

Measured before and after NFS-6975, all 32 circuit and sprint races, one player car with `-autodrive` against three opponents (seconds are the mean time of the opponents, resets are added up over 96 cars):

| Field | Time before | after | Resets before | after |
|---|---|---|---|---|
| RX7 against FOCUS, CIVIC, ECLIPSE | 157.4 s | 137.9 s | 15 | 10 |
| all stock GOLF | 179.7 s | 159.8 s | 20 | 11 |
| all stock MIATA | 174.1 s | 155.0 s | 20 | 11 |

Tests: `opponent_pace_speed_of_node`, `opponent_pace_skill_and_rubber_band`, `opponent_pace_pedals`, `opponent_pace_slip_cuts_the_pedal`, `opponent_pace_in_a_race`.

## Over-car with -autodrive

An own rule, not from the original (NFS-7222). With `-overcar` and `-autodrive` the player's car drives by the same code as the opponents (`RaceSimulation::follow_racing_line`): on the racing line of the fastest performance class, at the speeds the track gives for it, with skill 9 and without a rubber band. Not in drift races, their tracks have no racing line, and not in time trials on open tracks, which have a test driver of their own.

Before, it kept the limits of `AiDriver` (9 m/s2 in corners, 55 m/s), which are those of a stock car. An RX7 can corner at about 25 m/s2 on flat ground, with twice the grip at more. So an over-car was no faster than its driver allowed, and since the opponents drive at the original's speeds (6bd5c80e, NFS-6975) it came last.

Track 1001, one lap, `-overcar 2,2 -fixed-dt 0.0333`, RX7 against FOCUS, CIVIC and ECLIPSE:

| State | Player | Best opponent |
|---|---|---|
| before 6bd5c80e | 2:05.94, first | behind |
| 6bd5c80e | 2:07.47, fourth | 1:56.81 |
| before this rule | 2:07.24, fourth | 1:55.35 |
| with this rule | 1:20.05, first | not at the finish yet |

The opponents are not too fast. The game files name 1:18.38 as the best lap of this track (chunk 0x34201, +0x80), and the speeds of the racing line add up to 1:23.52 for the class of the stock RX7 (`LapTimeTable`, a flying lap). Over all 32 circuit and sprint races in the same setup the over-car now wins 27 instead of 0, with 9 instead of 16 resets. A stock car with `-autodrive` still comes last on 1001 (2:26.65 against 2:03.84): it keeps its careful limits.

Test: `over_car_wins_1001`.

## Racing lines of the opponents

Read in the machine code of `Speed.exe` 1.4 (NFS-6979), implemented in `game/road_walk.h`, `game/opponent_path.h` and `game/opponent_steering.h`. An opponent does not look for a line. The files of the track hold five of them, and the driver steers at a point some way ahead on its own.

**Which way** (0x44cf30, 0x5a53c0, 0x458bd0)

- The performance class of the car picks the line, as for the speed above.
- The driver keeps its node and walks from node to node: at least 10 nodes, and as far as the car gets in 2 s, but at least 50 m. It looks for the closest node anew when the car is beside the road by more than half its width and another road is closer.
- At a branch of the road the kind in the link decides (0x462840):

| Kind | Taken |
|---|---|
| 0, short cut | by the chance of the skill (table RacerAITuning, record +4): from 0 for skill 0 to 0.9 for skill 9 |
| 1, detour | by the chance in record +0, which is 0 for every skill |
| 2, the way goes on here | always |
| 3 | the road ends |
| 4 | half of the time |
| 5, 7 | never |

- Kinds 0, 1 and 4 are never taken in the first 12 s of the race (0x700a9c). A decision is drawn once and remembered until eight others came.
- Kinds 8 (other types of car) and 9 (crossing of the train, 0x454a20) do not occur on the 16 race tracks.

**The points** (0x45ae10, 0x45c370, 0x45c640)

- Every node gives one point: node, plus the offset of the line, plus what is left of the old line after a branch, plus the offset of the car's own way.
- After a branch the new line starts where the old one was and comes to its own place by 0.04 m per metre (0x5a5f80, 0x6b592c).
- A new path starts beside the line where the car is, or on the line if the car is less than 2 m away (0x6b74e4). From node to node it comes 1 m closer to the line (0x700638).
- That own offset stops half a car before the edge of the road. Above 26.8 m/s there is 0.25 m more room, above 29.5 m/s 0.5 m, not in the first 5 s (0x45c550).
- Points the car has passed are dropped (0x459710).
- A new point is left out when it is less than 1 m from the last one, or less than 20 m and backwards from it (0x4594d0, 0x6b7518, 0x6b751c). That happens at a branch, where the new road may start beside or behind the old one.

**Steering** (0x45fb30, 0x45e970)

- The driver steers on its own copy of the path. It has the same number of points, set at equal distances along the old line (0x459980, called by 0x45faf0). So its chords cut where the nodes are uneven. Fewer than three points stay as they are.
- The driver aims at a point on the path, measured from the car: 7.2 m ahead at a stand, 22.5 m at 53 m/s and 50.3 m at 160 m/s (0x70049c, times 0.9).
- There are two errors: the angle from the direction the car points in, and the one from the direction it moves in. The second one counts from 10 m/s on, fully from 20 m/s (0x7060c0). The first has a share of 0.3 as long as the two are less than 10 degrees apart, and all of it from 30 degrees on (0x7060a8). So a sliding car is steered by where it points.
- The error, its mean and its slope over five frames give the angle of the wheels. The gains depend on the speed (0x7003fc, 0x700424, 0x700474), the ones for the error and the slope also on the class (up to 1.2 and 2 times for class 3). At most 45 degrees.
- The angle changes by a limited step per frame, less at speed, and twice as fast back towards the middle (0x7005f8).
- The result is the angle of the wheels itself (0x4603d0). The limits for the player's steering do not apply.
- Right after a hard hit against a wall the angle is 100 times the error instead, so full lock towards the point (0x45f200 to 0x45f2af). It needs all of this: the full physics (car+0x28 = 1, so an opponent only in the 5 s after the player hit it), a front wheel on the ground, a track polygon with |normal z| below 0.1, a last impulse less than 0.2 s ago (0x6b7494) and more than 10 t m/s of impulses in that contact (0x6b7498). The impulses of a contact add up (0x465830) until none came for 0.3 s (0x420aa5).

**In the engine**

- Opponents in street races drive by this. The player's car with `-autodrive` and the autopilot keep their own line and steering, alone on the track they drive bit for bit as before.
- Where the road network gives no way on, the opponent uses the line of `AiDriver` again. A car that is reset is still put on that line.
- Own rule: evading traffic shifts the point ahead sideways. Passing, blocking and drafting shift the path, see the next section. The rule that takes the foot off the throttle at full lock does not apply on the road network.
- Own simplification: one sum of impulses for all walls of a car, the original has one for each polygon.
- Not implemented: with both front wheels in the air the original turns the wheels the way the car moves, at most 5 degrees (0x45f2b4).
- A byte in the link (+0xf, read at 0x4628b2) closes a branch. It is 0 in every link of the 16 race tracks and of the 14 drift and drag tracks, so our reader leaves it out (NFS-7020).

Measured before and after as above, on macOS. Only the three opponents count, so the numbers do not compare with the table above, which was measured in another way:

| Field | Time before | after | Resets before | after |
|---|---|---|---|---|
| RX7 against FOCUS, CIVIC, ECLIPSE | 138.0 s | 135.6 s | 12 | 3 |
| all stock GOLF | 138.9 s | 136.0 s | 9 | 1 |
| all stock MIATA | 140.1 s | 136.5 s | 15 | 6 |

Both sides were measured before the new landing of street props (NFS-6993). With it the opponents take 135.7, 135.6 and 136.3 s, with 3, 3 and 1 resets.

Tests: `opponent_path_points_of_the_line`, `opponent_path_over_a_branch`, `opponent_path_never_leads_back`, `opponent_branches_of_the_skill`, `opponent_steering_controller`, `opponent_path_in_a_race`, `opponent_path_points_are_even`, `opponent_wall_hit`.

## Actions of the opponents

Read in the machine code of `Speed.exe` 1.4 (NFS-7020, Avoid in NFS-7035, the reactions in NFS-7088, GetUnstuck in NFS-7149), implemented in `game/opponent_actions.h` with the ways past a car in `game/opponent_ways.h` and the reactions to crossing traffic, hits and accidents in `game/opponent_reactions.h`, backing out in `game/opponent_unstuck.h`. Caliko06's `docs/re/race_ai.md` describes Pass, Block and Draft, both readings agree. An opponent always does exactly one thing. In every frame the selector (0x44d8b0) asks for each action whether it wants to start, and a new one only replaces an action of a lower rank (0x44bc30).

| Action | Rank | Implemented |
|---|---|---|
| PickRouteToAvoidAnimation (0x454930) | 600 | no: the train, see below |
| GetUnstuck (0x451b00) | 500 | yes |
| Accident (0x452630) | 500 | yes |
| IJustGotHit (0x44ed70), AvoidCross (0x452b40) | 400 | yes |
| Avoid (0x44f8a0) | 300 | yes |
| Block (0x450ec0) | 200, class 2: 400 | yes |
| Pass (0x450730) | 200 | yes |
| Draft (0x450480) | 100 | yes |
| JustDrive (0x4501c0) | 0 | yes: the line as above, or the lane beside a car until the line is free |

All of them hand the path builder (0x45c370) an offset from the racing line. The path starts where the car is, or on the line if the car is less than 2 m away, and moves 1 m to the side from node to node.

**Pass** (0x450730, 0x450bb0, 0x4508f0)

- From 5 s after the start (0x6cc954). Of the cars ahead the farthest one that fits is taken.
- It fits when the gap is less than 3 s x (its speed minus the own speed + 1.5 s x the difference of the accelerations) (0x4569b0, 0x7006f0). The speeds have this sign in the original (0x57b109). So a faster car alone does not start a pass: it takes a better exit out of a corner, or a car ahead that brakes. A car that is simply slower is a matter of Avoid. It may be a racer, the player or traffic.
- The driver has to notice the car, as for Avoid (0x462740).
- The planner (0x45bae0) then has to find a way without a contact in the next 2 s (0x7006ec). It tries the way of now, the line (only if one of the two drives more than 20 m/s, 0x700674), the side the other car leaves open, and the other side. A way that asks for more than 30 m/s² sideways does not count (0x6b7530).
- If the car ahead is faster than 20 m/s, the pass only starts on the line or on the open side (0x450b40).
- The open side (0x45c0d0): both, if the cars are less than 2 m apart sideways and more than 5 m behind each other. Otherwise the side the driver is already on. It changes when there is less than both half widths + 5 m to the edge.
- The way beside a car (0x45c760, 0x45cea0) keeps 2 m of room, 1.5 m to the player, 5 m to a car slower than 5 m/s. The distance the two already have sideways comes on top when it is larger (0x45cea0). It gets there two nodes before the other car and stays 1 m off the edge.
- The planner runs again in every frame. When it finds nothing, or when the other car is no longer ahead, the driver goes back to the line.
- It ends after 5 s (0x6b75ac), or after 3 s when the other car is more than 10 m behind, measured between the bumpers (0x6b7630, 0x6b762c). The start may renew it for another car.

- While the other car is ahead and the speeds differ by at most 5 m/s (0x6cc954), an opponent asks for nitrous in every frame (0x44f6c0). It fires when none is running and the waiting time of its skill is over (0x462b30, field +0x34). Four wheels on the ground and the second gear, which 0x44cac0 wants everywhere else, do not matter here.

**Avoid** (0x44f8a0, 0x44faf0, 0x44fb30)

- It is asked before all others and replaces everything up to rank 300 except itself. So class 2 does not stop blocking for it.
- It counts every car in the list of neighbours: racers, the player, traffic, also oncoming. The list (0x57a910) reaches as far as the car gets in 3 s, at least 50 m (0x462390).
- It starts when the way the driver follows now touches another car within 2 s (0x457590, 0x7006ec). Both cars are boxes on their ways, traffic counts 1.3 times as large (0x6b7554). The earliest contact is the threat.
- An opponent that backs at 2 m/s or more in GetUnstuck or Accident counts 1.3 times as large as well (0x6b7548, 0x4579a6 to 0x457add), and its way goes straight on along its movement (0x456ce0). The original does the same for the searching car itself; that has no effect, because neither action searches for contacts.
- It also starts while the driver is still in the lane beside a car that is not behind it yet, when (gap / difference of the speeds + 0.3 s) is at most 4 s (0x6cc7b4, 0x6b760c, 0x7006ec). The difference is the other speed minus the own one, so a slower car ahead gives a negative time and always counts. At the same speed the other car has to be closer than 10 m (0x6cca94).
- Then the driver has to notice it: a random number in every frame against field +0xc of the skill record (0x77a004). If it does not, that car is ignored for 1 s (0x462740, 0x6b734c).
- The planner (0x45b150) keeps the way of now if that is clear, then tries the line. After that it tries the left and the right of every car ahead, the farthest first. If both sides of an oncoming car are taken, it tries the open side with 4 m more room (0x6b74f8).
- The best way is the one with the highest average speed. The open side of a car counts 1.2 times (0x6b74bc), unless the edge of the road cuts it off. Between equal ones the later wins, so the side of the closest car. On such an open side the driver no longer looks at that car itself.
- When nothing is clear it takes the open side of the car it would hit, unless the way of now hits something later than that (0.1 s of tolerance, 0x6cc7b8).
- It plans again in every frame. In the first 12 s of the race it does that only when the player is the threat, for others it keeps its way and brakes (0x435ca0, 0x700a9c).
- Without a clear way it falls back when the threat is ahead and less than 1 m beside it, between the sides of both cars: 0.1 m/s slower than the threat (0x44e850, 0x6b7618). For traffic it never brakes below 20 m/s (0x6b7610).
- Up to 20 m/s of its own it squeezes along the closer edge of the road instead (0x45c640). Below 10 m/s it goes round a car slower than 5 m/s without braking.
- It ends after 3 s when it started with a clear way, otherwise after 2 s. The original hands the flag "clear" over as if it was a time (0x44f750). There is no early end.
- The lane beside the car outlasts the action. JustDrive goes back to the line after 3 s (0x6b7624), if the line is clear.

**Block** (0x450ec0, 0x451190, 0x451230)

- When it starts and which car counts: [race/karriere.md](../race/karriere.md), "Aggression class". A car beside the road is not blocked.
- The goal is the lateral position of the car behind, measured from the own line. 1 m stays free to the edge (0x7061e8). The speed does not change.
- It is checked in every frame and ends with its reason.
- Table 0x77a330 holds a rank and a flag for each class. The flag lets the car move to the side and takes both half lengths into the gap. The file (chunk 0x34b00) sets it for all three classes.

**Draft** (0x450480)

- It gives no advantage, the driver falls back: when the nearest car ahead overlaps sideways and is less than 6 m away between the centres (0x6b7628), the wished speed is its speed minus (20 - gap) m/s (0x6b7620).
- The only ways into it are a pass whose car has left the race, and GetUnstuck without a road (0x44bbd0). It has no time limit and ends with any action of a higher rank. In our races it needs a Lap Knock Out.
- The slipstream has nothing to do with it, it belongs to the driving physics of every car.

**IJustGotHit** (0x44ed70, 0x452270, 0x4522a0)

- It starts when another racer touches the car, however lightly. Traffic does not count. The driver need not notice it.
- With several at once the player counts first. Otherwise a car ahead replaces one behind, and one with a smaller gap replaces one with a larger. The gap has its sign, so of two cars behind the farther one wins.
- It ends in the first frame without such a contact.
- The way leads into the lane beside the other car, on the side away from it (0x45ae10). Nothing checks whether that lane is free.
- The speed, always at least 20 m/s (0x6b76ac):

| Case | Speed |
|---|---|
| the other one is ahead, and the car is off the road within 1 s or already beside it and going out (0x44e9c0, 0x6b75f0) | what 0.2 s of full braking leave (0x44e950, 0x6b769c) |
| player ahead by more than both half lengths less 2.8 m (0x6b76a8) | 6 m/s slower than the player (0x6b76a0) |
| player side by side | speed of the road |
| opponent ahead | 0.1 m/s slower than it (0x6b76a4) |
| the other one behind | no limit (1000 m/s, 0x6cc844) |

- Full braking is the grip of the tyres on the weight and on half of the downforce (0x44e950).
- The lane outlasts the action, as with Avoid.

**AvoidCross** (0x452b40, 0x452bf0, 0x452d20)

- It starts when the first contact on the way of now, within 2 s, is a traffic car that came from a spawn point (chunk 0x34124). All other traffic is a matter of Avoid. The driver need not notice it.
- It remembers the side street, not only the car. It ends when the car has passed the middle node of that street by more than the wider half of the street and half its own length (0x5ab160, 0x5ab1b0). Until then it goes on, also without a contact, and takes over any new one.
- The planner (0x45d250) looks for a way without a contact for 2 s: the lane of now, or the line if the driver is beside a car, then the line, then lanes 4, 8, 12 m beside the line (0x6b7514) as far as the road goes. At each distance the side the crossing car comes from is first, so it passes behind it.
- With a clear way there is no limit on the speed.
- Without one it keeps its lane. If the gap to the other centre is at most 3 m when they meet (0x6b76c8), it wants to be through first: no limit, and nitrous (0x44f6c0). The original adds half of the own acceleration to the difference of the speeds, although that is the other speed minus the own one. So a car that accelerates is less likely to try.
- Otherwise it slows down to a share of its own speed by the time to the contact: 0 at 0 s, 0.9 at 0.67 s, 0.999 at 2 s, straight in between (0x6b76c4, 0x6b76cc, 0x6b76d0), at least 20 m/s (0x6b7610).
- At the end the lane goes back to the line at once (0x453060).

**Accident** (0x452630, 0x4526d0, 0x452710)

- It starts with fewer than two wheels on the ground and the car leaning by more than 45 degrees (0x6b76b0).
- The driver stops on the line. After 5 s (0x6b76b4) it asks to be put back on the road, by the same flag as a reset zone (0x427f53, 0x4314a0).
- It ends then, or when all four wheels are down and the car is upright.

**GetUnstuck** (0x451b00, 0x4519f0, 0x452070, 0x451dc0, 0x451f10)

- It is asked before all others and replaces everything up to rank 500 except itself, so also Accident. It needs a road under the path, 12 s of race (0x435ca0, 0x700a9c) and more than 6 s since its last start (0x462aa0, 0x6b7358).
- One of three reasons is enough:
  - The car is 20 m or more beyond the edge of the road (0x6b7690).
  - It is about to leave the road (0x44e9c0) at 25 m/s or less (0x6b7688), and the point it steers at is more than 60 degrees off the direction it moves in (0x4556d0, 0x6b75f4). About to leave means: off the road within 1 s (0x6b75f0), or already beside it and going further out. At 1 m/s or less the point 2 m ahead of the nose counts instead.
  - Something has been touching its front for 0.4 s (0x6b7680) while it drives 5 m/s or less (0x6b7684). It may be a wall, another car, traffic or a prop.
- The list of contacts (0x779be0) keeps the time of the first touch of each body and forgets it after 0.3 s without one (0x7000d8). A contact within 95 % of the width belongs to the front or the rear, one further out to the side (0x44ecd0, 0x6b75fc). Ahead is the direction of movement, or the heading below 1 m/s (0x464f20).
- The driver wants 15 m/s backwards (0x6b7674). The other value, 6 m/s (0x6b7678), is for every driver that is not an opponent, that is the traffic. In every frame it lays a new way from where the car is back to the racing line, 1 m to the side per node.
- The controller (0x45f790) changes direction like this: faster than 7 m/s the wrong way (0x6b7490 + 0x6ccc00) it brakes with 0.9 until 2 m/s are left. Then it takes the reverse gear and works the throttle as it does forwards, with both speeds taken as positive. While the car rolls backwards the wheels turn to the other side. After the action the same holds for the way back to driving forwards.
- It lasts at least 1.3 s (0x462ae0, 0x6b7350). It is 1.6 s (0x6b7354) for a car beside the road (0x44acb0) that has moved less than 0.2 m/s along the road (0x6b7340) on average over five samples 1.5 s apart (driver +0x4dc, 0x462430, 0x6b7344).
- After that it ends when nothing touches the front any more in the sense above, and the car points at the racing line at the next node, by 26 degrees or better (0x451dc0, 0x451cb0, 0x6b767c).
- It also ends then when something has been touching the rear for 0.4 s at 5 m/s or less, or when the car backs off the road and stands more than 70 degrees across it (0x451f10, 0x6b75f8). After 5 s it ends in any case (0x454c50, 0x6b75c0).
- At the end the steering and the pedals start afresh (0x452190, 0x45e650).

**The third value for the pedals** (action +0x1ec) has no effect. IJustGotHit, AvoidCross, Accident and GetUnstuck set it to 0 or 2, and 0x44c550 hands it to the controller with the wished speed (0x45e180), which keeps it at +0x208. After that only the code that saves and loads the state of the controller (0x45e205) touches it. No other instruction of the driver reads it, so there is nothing to implement. The second value goes to +0x204, a time that is only counted down (0x45f6f9).

**PickRouteToAvoidAnimation** (0x454930, update 0x454c90), not implemented

- It starts when a link on the path is closed by an animation, that is the train (link kind 9, 0x454a20). Such links do not occur on the 16 race tracks. Only the drag track 1201 has the train, and our drag drivers have a planner of their own.

**Other actions with a speed of their own**

| Update | What it does |
|---|---|
| 0x454490 | ObeyTrafficIntersections (vtable 0x6c92ac), only for traffic. `TrafficJunctions` handles right of way (0x5aaca0), and `Traffic::yield_at` slows or stops cars. Test `traffic_junction_right_of_way`. |
| 0x4515c0 | PullOver (vtable 0x6c925c), about 15 m/s (0x6b7658) or braking. The selector of the opponents never asks for it. Not implemented. |

**In the engine**

- Only opponents in street races act like this. The player's car with `-autodrive` and the autopilot do not: they evade traffic by the own rule in `AiDriver::avoid_obstacles`, as does an opponent without a road under its path.
- The ways are worked out along the road: distance ahead, and offset from the line. Another racer is taken to keep its distance from the line and its acceleration for 2 s, traffic its lane on the road, its speed and its speed across the road. The original uses their planned ways.
- Guess: beside any other car the way stays parallel for those 2 s. The original does that only beside the player and traffic (0x45cb00).
- Own rule: a car that is already further to the side than it needs stays there. In the original the way then moves out a little more in every frame, up to the edge of the road, and ours hit the wall where the road got narrower.
- Guess: traffic that counts 1.3 times as large grows in length and in width.
- The 30 m/s² are only compared with what the way adds to the bends of the line.
- A hit is a contact between two cars in the last step of the driving physics. A driver on its side for 5 s is put back like one that lost the road; the own rule for a car that makes no progress stays beside it.
- When the crossing car is gone but its street still lies ahead, the driver follows the line without a limit, as in the original.
- Crossing traffic is rare in our street races: with the highest traffic, in 4 of 288 races an opponent had to react to it.
- Own simplification: there is one timer for each end of the car instead of one for each body that touches it (`game/touch_timer.h`). A touch goes on when another body takes over.
- An opponent without a road under its path and the player's car with `-autodrive` keep the own rule for backing out in `AiDriver::back_out`.
- Not implemented: the bend ahead that picks the side when both cars are on the line and more than 50 m apart (0x5a6860).

Measured on macOS as above, 32 races each, only the three opponents count:

| Field | Time without actions | Pass, Block, Draft | with Avoid | with reactions | Resets without actions | Pass, Block, Draft | with Avoid | with reactions |
|---|---|---|---|---|---|---|---|---|
| RX7 against FOCUS, CIVIC, ECLIPSE | 135.7 s | 135.8 s | 135.7 s | 135.4 s | 2 | 0 | 2 | 2 |
| all stock GOLF | 136.0 s | 136.0 s | 136.0 s | 136.1 s | 5 | 1 | 0 | 0 |
| all stock MIATA | 136.3 s | 136.3 s | 136.0 s | 136.7 s | 2 | 2 | 0 | 5 |
| all stock CIVIC | 137.7 s | 137.6 s | 136.3 s | 135.8 s | 0 | 1 | 1 | 1 |
| all stock FOCUS | 136.2 s | 136.5 s | 136.1 s | 136.0 s | 0 | 1 | 0 | 1 |
| all stock ECLIPSE | 135.5 s | 135.2 s | 134.7 s | 134.8 s | 0 | 3 | 0 | 0 |
| all stock RX7 | 136.4 s | 136.2 s | 136.1 s | 135.8 s | 6 | 3 | 1 | 0 |
| all stock NEON | 135.8 s | 135.9 s | 135.6 s | 136.0 s | 2 | 0 | 0 | 1 |
| all stock SUPRA | 135.2 s | 135.6 s | 135.6 s | 135.6 s | 2 | 3 | 2 | 1 |
| together | | | | | 19 | 14 | 6 | 11 |

The races change with every detail, so a few resets more or less in one field are chance. The seed of the race alone moves the sum more than the reactions do:

| Sum of the nine fields | seed as above | 2 | 3 | 4 | 5 | together (1440 races) |
|---|---|---|---|---|---|---|
| with Avoid | 6 | 19 | 16 | 13 | 12 | 66 |
| with reactions | 11 | 15 | 17 | 14 | 13 | 70 |

With the highest traffic it is 27 resets both before and after the reactions. So they make no measurable difference to the number of resets.

Backing out by GetUnstuck, the same 1440 races (nine fields, seed as above, 2, 3, 4, 5), only the three opponents count:

| | seed as above | 2 | 3 | 4 | 5 | together | Races an opponent or the player's car does not finish |
|---|---|---|---|---|---|---|---|
| own rule for backing out, reset after 8 s | 11 | 15 | 17 | 14 | 13 | 70 | 0 |
| GetUnstuck, no reset after 8 s for the opponents | 10 | 15 | 18 | 16 | 7 | 66 | 0 |

- The mean times are the same within 0.2 s per field. The difference of the resets is chance.
- An opponent hangs for longer than 8 s now and then: a car that hits a wall right after the start may only back out after 12 s of race, and then not again for 6 s. The own reset after 8 s of standing (`RaceSimulation::kStuckReset`) cut into that, and without it nothing got worse. So it holds only for the other cars of the computer: the player's car with `-autodrive`, drag, and an opponent without a road under its path.
- The own reset after 15 s without progress on the route (`kNoProgressTime`) stays for all. With neither of the two, 28 of 864 races (seeds as above, 2, 3) were not finished, 26 of them because of the player's car and 2 because of an opponent.
- The points that lead backwards at a branch (0x4594d0, "The points" above) matter here. As long as they were kept, the point ahead lay behind the car for a moment, and GetUnstuck started in the middle of the drive.

Tests: `tests/test_opponent_actions.cpp`, `tests/test_opponent_reactions.cpp`, `tests/test_opponent_unstuck.cpp`.

Neue Felder in `CarInfo`: `cg_offset` (phys+0x0), `inertia_matrix` (phys+0x120), `ground_yaw_inertia` (phys+0x160), `suspension[2]` (phys+0x170/+0x190), `transmission.clutch_stiffness` (phys+0x1c4), `steering_ratio` (phys+0x270), `yaw_limit_alt` (phys+0x28c), `top_speed_limit` (phys+0x290).
