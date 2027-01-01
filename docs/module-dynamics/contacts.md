# Modul dynamics: Fahrphysik nach dem PhysicsMover von Speed.exe: contacts

Part of [module-dynamics.md](../module-dynamics.md).

## Size of an impulse: the inertia stays in model axes

An oddity of the original. The size of an impulse is the closing speed divided by the sum of 1/m + n·((I⁻¹(r×n))×r) of both bodies. `0x46ba50` calculates this term from an arm r and a normal n in world axes, but the inverse inertia I⁻¹ comes in model axes. For a car `0x46a0c0` takes it from the rigid body (+0x150, or +0x190 when +0x138 is set) and only scales it by 0.4 (1.0 after a crash). So the same hit is stronger or weaker depending on which way the car points.

It holds for every contact. Walls, cars and street props all go through `0x592fd0`, `0x46b790` and `0x46bae0`, which calls `0x46ba50` for each of the two bodies without asking for their type (`0x46be36`, `0x46be5c`). The matrix comes from slot +0x5c of the vtable: car `0x46a0c0`, street prop `0x5951a0`, track polygon `0x466780` (all zero).

| RX7 at 20 m/s straight into something fixed, contact 1.8 m in front of and 0.6 m above its centre of mass | Original | re-nfsu |
|---|---|---|
| Car points along x | 35.95 | 35.95 |
| Car points along y | 25.89 | 25.88 |

The values of the original come from its machine code (`0x46bae0`) run in a CPU emulator. Until NFS-6992 the engine turned the inertia with the car and gave the same impulse for both.

Only the size is affected. The spin that follows from the impulse uses the turned inertia (`0x585810`). Implemented in `Vehicle::collision_term`, test `contact_impulse_inertia_not_turned`. For street props: [module-street-props.md](../module-street-props.md).

## Vertical part of an impulse

`Contact::ResolveImpulse` 0x46bae0 has one factor on the upward part (z) of an impulse, 0.25 (0x6b7268, its only two readers are 0x46c572 and 0x46c5a1). The byte +0x15 of a body is its type: 0 car (vtable 0x6c8798), 1 street prop (0x6b8b18), 3 track polygon (0x6c8720).

| Contact | Upward part on the car | Where |
|---|---|---|
| Car against a track polygon (wall) | unchanged, up and down | 0x46c531 to 0x46c568 finds no car to scale, the jump 0x46c59b leaves both impulses alone |
| Car against a street prop whose counter +0x130 is above 0 | times 0.25, and 0 if it points down | 0x46c536 to 0x46c5c2 |

The counter +0x130 counts the contacts with a wall: 0x465640 raises it (0x4656ea, 0x465766) when 0x466500 finds a track polygon with |normal z| < 0.1 (0x6cc7b8) in the pair, and lowers it when the contact ends (0x465750).

No other place shortens the z part of a car against a wall: the friction part has its own factor for walls, 1.0 (0x6b7264, at 0x46c1c0), and `ApplyImpulse` 0x46a260 scales all three parts alike. Until NFS-6930 the engine applied the 0.25 to every wall contact of a car.

## Bounce at a wall

0x46c620 (called at 0x46bde0) halves the restitution of a contact (0x6b7254, so 0.05 instead of 0.1) when all of this holds:

- One body is a car, the other a track polygon with |normal z| < 0.1 (0x6cc7b8). A street prop never counts, also not one that holds like a post.
- |cos| of the angle between the arm from the centre of mass to the contact (normalised, 0x567370) and the forward axis of the car (0x46a220: car+0x90) is below 0.9 (0x6b7250).

So a car that scrapes along a wall or meets it with a corner sticks to it more than one that drives into it head on. Implemented in `Vehicle::resolve_contact`, test `dynamics_wall_bounce`.

## Sliding along something that does not give way

A contact counts as one with a fixed body when one side has 1/m = 0 (vtable+0x58) and the other is a car (type 0) whose friction is 0.3 and whose up axis has a z part above 0.7 (0x6cca04; 0x46c00c to 0x46c098, car+0xb8). Two bodies have 1/m = 0:

- a track polygon, always
- a street prop as long as it still stands (prop+0x15c is not 0, 0x595170). Once it has come loose it has its mass and the normal contact.

**Friction:** 0.1 (written at 0x46c09b) in place of the larger value of the two bodies. A car on its side keeps the 0.3. Implemented in `Vehicle::against_fixed`, test `wall_slide_friction`. The sound of a hit takes the direction of its impulse from the same value.

**Brake:** above 30 m/s (0x6ccac0, whole speed of the car) an impulse of 0.4 (0x6b7258) against the motion of the car is added to the one on the car, x and y only (0x46c223 to 0x46c301). It slows a car of up to 1.85 t by 0.22 m/s per contact. The sign is easy to misread: 0x6cc8a8, which 0x46c28d divides by the speed, is -1.0, so the impulse points backwards. The code also has a softer value, 0.025 (0x6b725c) times the speed, for up to 16 m/s. The limit of 30 m/s makes it unreachable.

**Arm:** in the same case the arm of the car is multiplied by |J| / (|J| + speed / 1.75) (0x6b7260, 0x46c31e to 0x46c34a), with |J| the impulse before the brake. The condition before it, |J| + speed above 1, always holds above 30 m/s. A light touch at 40 m/s keeps only a few percent of its arm: at high speed a wall slows a car but hardly turns it. The damage gets the short arm as the place of the hit (0x46a31e).

Implemented in `Vehicle::apply_fixed_impulse`, tests `wall_slide_brake` and `wall_slide_turns_less`. The original also treats a car without a rigid body as fixed (0x46a080). Here every car has one.

## Arm of a crash

A car with all four wheels on the ground (car+0x3cc == 4) takes the impulse of a crash at an arm without its part along the car's up axis car+0xb0 (0x46c3f3 to 0x46c52a, each of the two bodies by itself). It turns, but the hit does not tip it over. The impulse itself is computed with the full arm.

This holds only while the contact pair is marked at +0x10. 0x465eb4 sets the mark when the contact brings a car into reset state 1: impulse of 30 or more, one of the cars in state 0 until then, and the other body is a car or a train (type 4, 0x4663d0). Walls and street props never get there. A new pair starts without the mark (0x4656b7).

Implemented in `Vehicle::collide` for two cars (`Vehicle::crash_arm`), test `dynamics_crash_stays_flat`. Different here: the mark of the original lasts until the two bodies part. The engine has no pairs and shortens the arm for the crashing hit alone. Train contacts go through `Train::collide` and `Vehicle::collide_with_train`, tested by `train_hits_player`.

## Contact search

Which cars and walls touch, as in `Speed.exe` 1.4. Sources: the decompiled functions named below, read only.

| Original | Here |
|---|---|
| Body of a car: the convex hull `<NAME>_CV` of `Cars/<NAME>/GEOMETRY.BIN` (chunks 0x39200..0x39202, loader 0x472b00, chosen by name 0x57f0d0), around the centre of mass (0x469b00, 0x472e40) | the same hull (`assets/collision_shape`, `physics/convex_hull`, `CarInfo::hull`); without one a box of the dimensions, which does not touch the road |
| Body of a wall: one per track polygon, the face and 1.0 m behind it (0x46a440, 0x473480, thickness 0x6b7270) | the same slab (`ConvexHull::slab`), for the flag 2 polygons. The others: [The body on the road](#the-body-on-the-road) |
| Distance of two bodies by GJK (0x471de0), then the time of impact within the step (0x467700); contact points from GJK | overlap test by separating axes after the step (`hull_overlap`), shortest horizontal move apart; the contact point is the car's deepest points, or the part of the wall face inside the car when a wall end sticks into a side |
| Sphere test before GJK (0x467390): a wall counts only while the car's centre of mass is in front of its face | the same test, then a radius test |

The bodies are the same in both, what differs is the moment inside one step. The original stops at the time of impact, here the car is moved out after the step (at 60 Hz at most 1.3 m of travel at 80 m/s, the car is 4.4 m long).

Until 2026-12-27 the walls were tested against two spheres of 1 m radius and cars against each other as flat boxes of the dimensions. Measured against the hulls, this was wrong by:

| Case | Two spheres | Hull |
|---|---|---|
| Half width at the middle of the car (GOLF), a wall end or post against the side | 0.00 m, went 0.88 m into the car | 0.88 m |
| Front, head on (MIATA) | 2.30 m ahead of the model origin, hit 0.46 m early | 1.84 m |
| Corners of the SUV | up to 0.59 m inside the wall | contact |
| Traffic BUS, 12.5 m long | up to 4.21 m inside the wall | contact |
| Under the road: walls of the level below (TRACKB1003 bridge, ramp on 1105) | reached, needed an own rule (card 3514) | the GOLF hull starts 0.183 m above the model origin, so never reached |

Reference numbers of the game data (test `collision_car_shapes`): GOLF hull 41 points and 78 triangles, x -2.167..2.073, y -0.885..0.887, z 0.183..1.269 m. The hulls of the scenery props (`CS_*`, `ZCS_*` in TRACKB): [module-street-props.md](../module-street-props.md). 0x57f020 can look for a second hull for a widebody kit, but there is none to find: every car's GEOMETRY.BIN holds only the shape `<NAME>_CV` (all 35 checked, CIVIC has it twice), and TRACKB1001 has only `ECLIPSE_CV` besides the props.

## The body on the road

The wheels carry the car, but its body is solid on the road too: on the roof, on the side, and with its floor after a hard landing. Read in the code of `Speed.exe` 1.4, implemented in `physics/road_contacts` (NFS-7663).

**Which polygons.** 0x469810 gives a body to every polygon near the car, up to 48, without a look at its flags: road, wall (flag 2) and flag 8 alike. The only filter, 0x469a00, asks whether the plane of the polygon cuts the cylinder around the hull. Which corner of the hull touches is left to the distance search (0x471de0), all corners count.

**In which order.** All bodies first move by the whole frame. Then 0x420380 takes the contacts one after the other, the earliest first, at most 20 per frame (0x700e5c) and 2 per polygon (0x700e60):

1. **Moment.** Eight halvings of the frame (0x46ae60) look for the moment at which the gap is above 0.1 mm and at most 5 mm. Place, axes and speed lie on the straight line between start and end of the frame (0x468fe0). If the two still overlap then, the car is pushed out along the normal in growing steps, at most 0.15 m up or down (0x46b260).
2. **Side.** The normal is that of the polygon. It points to the side where the middle of the hull was at the start of the frame (0x46b070, 0x468ec0), so a car that is once below the road is held from below. The first touch chooses the side, and it stays (pair +0x274, switch 0x700090 = 1) as long as the two are near each other (list 0x779be0). A car that tips over an edge is not pulled through the road that way. For all cars on all tracks (`race_ai_finish_all_tracks`) the held side never differed from the one of the step.
3. **Impulse.** The car goes back to that moment, except for its spin, and gets one impulse if the two close in (0x46b5e0, 0x46bae0). Wheels, springs, bump stops and forces follow twice, before and after the impulse (0x46b744, 0x46b75a: 0x4772e0, simple physics 0x474ca0). The second time the wheels have not moved, so the dampers do not take the way back for a movement. Without it the damper of one axle throws the car: two opponents then left the road on 1002 and 1104r.
4. **On.** It drives on with its physics for the rest of the frame (0x4264d0).

**Impulse.** The one of a wall contact, with other friction:

| | Restitution | Friction | Source |
|---|---|---|---|
| Car | 0.1 | 0.3 | 0x466900, 0x466910 |
| Road (neither flag 2 nor 8) | 0.1 | 0.6 | 0x46a910, 0x7000d4 |
| Flag 8 | 0.1 | 0.3 | 0x46a910, 0x6cc7b4 |
| Car with an up axis z above 0.7, against any of them | 0.1 | 0.1 | 0x46c09b |

So the 0.6 of the road only counts for a car on its roof or side. The restitution is not halved, that is for walls (0x46c620). Above 30 m/s an upright car also gets the brake and the short arm of a wall contact.

**What follows from a contact.** The car goes to reset state 2 until it stands on four wheels again (0x467220, 0x42a530). Only a car or a train brings it to state 1 (0x465d00). The steering stays as it is: 0x467360 marks cars, props and flag 2 only. In drag an impulse from 35 on totals the car, the code does not ask what it hit, so the road counts there too.

**Simple physics.** A car with the MellowMover has the same body (0x469f30), so all of this holds for opponents and hit traffic.

**Different here:**

- A new polygon body is 1 m deep for its first test and thin after that (0x467db0). Here it is always thin. The two differ only if the hull gets through a polygon within one frame, which takes 65 m/s straight down.
- A contact counts for the reset state in its frame only, in the original for 0.3 s after its last impulse (0x7000d8), like the walls here.
- Walls stay with their own test after the road contacts.
- The sparks are missing (0x465830). The sounds: [module-audio](../module-audio/impacts-and-wind.md#hits-on-walls-the-road-and-cars).

Reference cases, GOLF at 60 Hz (tests `collision_car_on_roof`, `collision_car_on_side`, `collision_car_floor`). They are numbers of the engine, not measured in the original:

| Case | Lowest point of the hull, full physics | Simple physics | Before | Largest impulse |
|---|---|---|---|---|
| On the roof, 2 m up | 0.011 m in the road, rests on the roof | 0.016 m in the road | fell 446 m in 10 s | 6.2 |
| On the left or right side, 2 m up | 0.001 m in the road, tips over onto its wheels | the same | fell 446 m in 10 s | 7.4 |
| Lands at 8 m/s on a crest, 30 % down to both sides | 0.022 m above it | 0.021 m above | 0.12 to 0.16 m in it | 9.9, simple 9.1 |
| Lands at 10 m/s with the nose 20° down | touches it, 0.000 m | 0.001 m above | 0.13 m in it | 5.1, simple 5.5 |
| Lands flat at 12 m/s | 0.129 m above the road | 0.094 m above | the same | none, the bump stops hold it |
