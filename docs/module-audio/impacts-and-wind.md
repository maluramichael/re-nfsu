# Modul audio: Ton über DirectSound 8: impacts and wind

Part of [module-audio.md](../module-audio.md).

## Street props

NFS-6929, `engine/audio/prop_hit_sounds.*`. Addresses are from Speed.exe 1.4 (US). `StreetProps::collide` -> `RaceSimulation::take_prop_hits` -> `fill_sound_input` -> `RaceSounds::update`.

| Rule | Address |
|---|---|
| Bank `IMPACT`, class `IMPACT_SMOKABLE`, places 1 to 29. The kind of the prop chooses one to three samples, which take turns, beginning with the second | 0x52f7b0 |
| Signs of metal, parking meters, small and big metal parts and props without a kind sound the same, and so do signs of wood, market stalls and sandwich boards | 0x52f7b0 |
| Strength: the speed the first impulse gives the prop, 21 m/s and more is full. A prop that holds gets none and stays silent | 0x531670, 0x595170 |
| One sound per contact of a car and a prop. It ends after 0.3 s without a push | 0x530240, 0x7000d8 |
| Hits of the player always sound, others from strength 10 of 127 on, and none while the prop still sounds | 0x5314e0 |
| Volume 28500 of 32767, five voices: hits of the player first, then the nearest | 0x6f4f24, 0x52fb60 |
| The first hit that knocks a water drum loose also starts place 4 of `ROADNOISE_00` (class `FX_ROADNOISE`, index 3, mode 1 as for the road transitions), once per drum | 0x532440, call 0x53259b, class 0x6f81b8 |
| Its volume: 22000 of 32767, times 16000 at 15 mph rising to 32767 at 60 mph of the car. Side and volume stay as at the start: the function for changing them (0x5322b0) stands in the class's table, no call to it was found | 0x6f4f2c, ramp 0x736750 |
| Distance: full up to 10 m, silent at 60 m ahead and behind; 8 and 35 m at the side | 0x6f4810 |

The curves from strength to volume, pitch and fade-in stand in the bank and are read from there, as for the engines. A weak hit fades in within up to 167 ms and sounds higher, a hard one starts at once. The pitch also varies at random by up to 150 of 4096 either way. Its program is described under [The mixing rules in the bank](driving.md#the-mixing-rules-in-the-bank).

Own value: one second for how long a prop counts as sounding. The original asks the voice. Nobody has compared it with a recording of the original yet.

## Springs, tunnels, passing objects, wind

NFS-6493. Addresses are from Speed.exe 1.4 (US). They sound for the player's car only and take the same way as the sounds above. The random numbers come from `audio/sound_random.h` as well.

| Sound | Bank and places | Trigger | Address | Code |
|---|---|---|---|---|
| Landing | `IMPACT` 42 | both front wheels are back on the ground after more than 0.1 s with all four in the air. Strength 40 to 100 % by how far the front springs are pressed | 0x526db0, 0x526b50, ramp 0x7058f0 | `suspension_sounds.*` |
| Bottoming out | `IMPACT` 30 to 32 at random | three or four wheels on the ground and the impulse of the bump stops in this frame is above the lower limit of the surface (row 4 of the surface effects). Full strength at the upper limit | 0x428bde, 0x526c70 | `suspension_sounds.*` |
| Tunnel, reflection | the player's `EXH` bank a second time | the car is in a zone of type 5 (not on a road above it). Rises within 0.5 s, ends at once outside. Engine speed is the mean of three frames, always under full load, pitch 300 lower. It comes from behind and from the side of the nearer wall | 0x52b2d0, 0x52b500, 0x52b690, 0x52bc50, walls 0x443e00 | `tunnel.*`, `EngineSounds::reflect` |
| Tunnel, rush along the walls | `ENV_COMMON` 12 on the way in, 13 on the way out | crossing the mouth of a tunnel with mark 1 (zone +0x7c) at 45 mph or more and not sliding (cosine 0.8). Slower or sliding, it fades | 0x52b760, 0x52b8c0, 0x52bb90, 0x52ba50 | `tunnel_rush.*` |
| Lamp post | `ENV_COMMON` 1 to 5 at random | the car enters the sphere of a lamp post faster than 18 m/s. Louder up to 40 m/s, pitch by speed, the side follows the post | 0x4281e0, 0x526320, 0x534df0, 0x534c50 | `passing_objects.*` |
| Pillar | `ENV_COMMON` 9 | the same with the sphere of a pillar | 0x535190 | `passing_objects.*` |
| Wind | `WIND_00` 1 to 3, blended by speed, on two sides | always: one point left and one right of the car. With speed they come closer (65 to 14 m) and move from ahead to the side. Outside the hood view a third as loud | 0x535710, 0x535c90 | `wind_noise.*` |
| Wind at a crossing | the same loops | the car enters the sphere of a crossing (radius above 14 m) at 18.8 m/s or more: the two points stay behind while the car drives on, then return to it | 0x535e90 | `wind_noise.*` |

The lamp posts, pillars and crossings are places in the track file: chunk 0x36003 inside 0x80036000 of `TRACKB<id>.lzc`, rows of 32 bytes from the next 16 byte border on, kind 0x10007 (`assets/sound_spheres.*`). Track 1001 has 266 lamp posts, 17 pillars and 70 crossings. Two samples of one kind can sound at once, and a post does not sound again until another one took its voice.

### What the banks do with speed and strength

**Wind** (`FX_WIND`). The game hands over volume and direction for each side and the speed as 0 to 1040 (0x535710, scale 0x6ccbf4, limit 0x535c90). The program has six voices, the three samples for each side:

- Three curves over the speed give the volume of the three samples, each follows within 200 ms. Measured from the bank with `audio_wind_samples`:

| Speed | Sounding samples |
|---|---|
| 10 m/s | 1 |
| 20 m/s | 1, with half as much of 2 |
| 40 m/s | 2, with half as much of 3 |
| 58 m/s | 3 |

- Another curve raises the pitch with the speed. The left side is a little lower than the right one.
- Each side swells and fades on its own between half and full volume, with a new random target every 350 ms (nodes 28, 10, 7 and 29). The pitch wavers along a short curve that node 6 steps through.
- **Node 12 does not choose the samples.** Its only trigger is the release of the sound. While the wind blows it gives 0 and the speed alone counts; after the release it would put in a fixed speed of 1000.

**Hits** (`IMPACT_WORLD`, from 0x5259e0). The game hands over a fixed volume (landing 29500, bottoming out 25000, 0x6f4ed0 and 0x6f4ec8), the index of the sample (12, or 0 to 2) and the strength as 0 to 127. The strength does two things:

- Volume by a curve that rises steeply: 40 % of the strength is already 61 % of the volume.
- Pitch by a second curve: soft hits sound higher, hard ones lower, by up to a sixth. A random part of 150 up or down (4096 is the recorded pitch) is drawn once at the start.

A bank that cannot be read leaves its sound silent, with a line in the log.

### Notes

Tunnel zones without the mark, such as those of track 1001, only reflect. With two players in split screen there are no tunnel sounds (0x52b2d0).

Assumptions:

- Index k of a class is place k + 1 of its bank, as for the other sounds.
- Left and right of the reflection: louder towards the nearer wall. Only the angle was read, not the sign.
- In the original the reflection's volume is taken from one of two fields by camera view; that they are engine (hood view) and exhaust (outside) is likely, not proven.
- The points of the wind at a crossing move by one millisecond's step per frame in the original. Here this is a fixed share for 60 frames per second.

Tests (`tests/test_place_sounds.cpp`): `audio_landing`, `audio_bottom_out`, `audio_tunnel_place`, `audio_tunnel_rush`, `audio_tunnel_reflection` (real bank, mixed offline), `audio_passing_objects`, `audio_wind_noise`, `audio_places_paused`, `audio_places_on_track`, `audio_places_from_race`. `audio_race_mix` names each of these sounds with its trigger. The programs of the banks (`tests/test_sound_modules.cpp`): `audio_patch_nodes`, `audio_patch_flag`, `audio_patch_first_parameter`, `audio_patch_refused` on made-up modules, `audio_wind_samples`, `audio_wind_gusts`, `audio_impact_strength`, `audio_wind_and_impact_damaged` with the player's banks.

### Hits on walls, the road and cars

NFS-6935, the road NFS-7664. Code: `audio/world_hit_sounds`, filled by `app/hit_sound_input` from the contacts the simulation already collects for the sparks. Addresses are from Speed.exe 1.4 (US).

A contact (0x465830) gets one of three classes of sound by the two bodies in it (0x530100): street prop, car against car, everything else (wall and road). It starts its sound with the first impulse (0x531350).

**The sample depends on the side of the car, not on the strength.** Samples are taken in turn, the counter moves on before it plays.

| Hit | Samples | Places | Volume (0x6f4f08) | Full strength at |
|---|---|---|---|---|
| wall, nose or tail | 9 to 11 | 39 to 41 | 32767 | 51 t*m/s |
| wall, side | 5 to 8 | 35 to 38 | 22000 | 39 t*m/s |
| road, roof or side of the car | 5 to 8 | 35 to 38 | 22000 | 3 t*m/s |
| road, floor | 0 to 2 | 30 to 32 | 20000 | 3 t*m/s |
| road, car tilted in between | 9 to 11 | 39 to 41 | 32767 | 51 t*m/s |
| car, nose or tail | 9 to 11 | 39 to 41 | 32767 | 36 t*m/s |
| car, side | 5 to 8 | 35 to 38 | 22500 | 3 t*m/s |

- **Which side, wall** (0x531dd0, sample 0x531f60): the angle between the car's forward direction and the impulse. A cosine above 0.707 is nose or tail.
- **Which side, road** (the same 0x531dd0): when the impulse points up or down (z above 0.707), only the up axis of the car counts. Its z below 0.1 is the roof, so a car on its side sounds like one on its roof. Above 0.707 it is the floor, in between it counts as the nose. A steep face without the wall flag, such as a kerb, counts like a wall. The roof and the side at a wall share one counter for the samples (0x78ea90).
- **Which side, car** (0x531ac0, sample 0x531d10): a hit on the side needs two cars that point the same or the opposite way (cosine above 0.707) and a contact that is not in front of or behind both of them (cosine 0.8 from the centre of a car).
- **Strength** (0x530f80): the impulse divided by the last column, 0 to 1, handed to the program of the bank as 0 to 127. The last column is 3 (0x6b642c, 0x6b644c) times a factor per side (0x6b6450). Volume and pitch follow from the program, see [Hits](#springs-tunnels-passing-objects-wind).
- **There is no threshold.** A weak hit is only quiet.
- **Repeats**: a contact sounds once and ends 0.3 s after its last impulse (0x530a50, 0x7000d8). A new contact with a wall is silent while the car still rubs along one with nearly the same direction (cosine above 0.8, 0x531ff0).
- **Repeats on the road**: every polygon is a contact of its own, so a car that slides on its roof hits again at each one. A new contact with an impulse up or down is silent when the last hit that sounded, of any car, had nearly the same direction (cosine above 0.95) and was less than 1 m away (0x531ff0). It stays silent until it is over (0x531150).
- **Distance**: full up to 10 m, silent at 80 m in front and at 30 m beside and behind (0x6f47a0). Hits of opponents and traffic are heard too.
- **Voices**: five (0x6f7e94). The player's own hits come first, then the nearest (0x52fb60).

Assumptions and own values:

- The simulation does not name the cars of a contact. The nearest ones to its point are taken.
- The direction at a wall comes from the wall polygon nearest to the point, with the friction of the contact formula.
- In the original every wall polygon is a body of its own, as those of the road are here too. Here two hits of a car are the same wall when their directions are within the 0.8 above, for nose hits too. The latest hit counts, so a wall that bends stays one wall.
- The five voices are shared with the street props in the original, here each has five.
- A sound counts as sounding for 1 s.

Tests (`tests/test_world_hit_sounds.cpp`): `audio_world_hit_contacts`, `audio_world_hit_volume`, `audio_world_hit_voices`, `audio_world_hit_sides`, `audio_world_hit_road_parts`, `audio_world_hit_road`, and with the player's files `audio_world_hit_bank`, `audio_world_hit_from_race` and `audio_world_hit_road_from_race`.

### Scraping along walls and on the road

NFS-6945, the road NFS-7664. Code: `audio/scrape_sounds`, from the same contacts as the hits (`app/hit_sound_input`). Addresses are from Speed.exe 1.4 (US).

**Only walls and the road scrape, and they all sound the same.** The bank `SCRAPE_MB` holds one sample, and the game always asks for index 0. The kind of the contact (0x52f6f0) decides:

| Contact | Scraping |
|---|---|
| wall, road | index 0, place 1 (0x531470) |
| car against car | none: the function that starts the sound (0x531080) returns at once |
| street prop | none: its test whether it may scrape (0x5314d0) always says no. A class for it exists (0x6f8188), but no caller gets there and the bank does not have it |

The surface plays no part. 0x52f650 only notes who takes part (player, prop, ground, two cars, any car).

What the program gets (starter 0x52f380, each frame 0x530e80 and 0x530d80):

| Parameter | Value |
|---|---|
| 0 volume | 20000 of 32767 (0x6f4f28) times the distance, the same reach as for hits (0x6f47a0) |
| 1 pitch | 0x1000 all the time (0x531121), the program does not use it |
| 2 direction | the one at the start. The game keeps a mean over the last frames as well, but never reads it |
| 3 sample | 0 |
| 4 strength | 0 to 127 for 0 to 40 m/s (0x6b6430 to 0x6b643c). It is the speed of the contact along the surface (contact +0x40), the one the sparks take, not an energy (0x531030) |

- The program makes volume and pitch of the strength: louder and higher with the speed, both waver a little.
- **Start and end**: it starts with the first push, there is no lowest speed. It ends 0.3 s after the last push (0x530a50, 0x7000d8) and fades within 0.133 s (0x5307e0).
- Opponents and traffic scrape too.

Assumptions and own values:

- In the original every wall polygon is a body with a sound of its own, so two can overlap for a moment where one ends. Here a wall that goes on is one sound, by the same rule as for the hits (`audio/world_contact`). On the road each polygon has its own, as in the original.
- The original has no limit for the number of these sounds, here there are five.
- Nobody has compared it with a recording of the original yet.

Tests (`tests/test_scrape_sounds.cpp`): `audio_scrape_contacts`, `audio_scrape_strength`, `audio_scrape_road`, and with the player's files `audio_scrape_samples`, `audio_scrape_from_race` and `audio_scrape_road_from_race`. Damaged files: `broken_engine_sounds`.
