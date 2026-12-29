# Modul audio: Ton über DirectSound 8: driving

Part of [module-audio.md](../module-audio.md).

## Fahr- und Menügeräusche

Weg eines Tons: `RaceSimulation` -> `app/race_sound_input.cpp` füllt `RaceSoundInput` -> `RaceSounds::update` (Zeitschritt vom Modus) -> `SoundCommand` -> `SfxPlayer` -> `Mixer`. Menü: `FrontEndFlow::take_ui_sounds` -> `GameAudio::menu_sound`.

Die Zuordnung Klasse zu Bank folgt daraus, dass der Klassenname im Modul steht (`FX_SKID`, `FX_WIND`, `FX_NITROUS_01`, `FX_SHIFTING_01`, `IMPACT_WORLD`, `SCRAPE_WORLD`, `PlayCommonSample`). Welche Probe ein Modul bei welchen Werten spielt, steht in seinem Knotengraph; read so far for the engine banks, the wind, the hits, the tyres, the scraping, the turbo and the road.

| Ton | Belegt | Annahme |
|---|---|---|
| Menü | FE_COMMON, Probe 0 hoch, 1 runter, 2 links, 3 rechts, 4 Auswahl, 5 zurück, 10 Meldungsfenster (`FEScreenSound_MapEventDefault` 0x4ccd20, `PlayUISoundFX` 0x51c770, Ereignisnamen `FE_SOUND_*` 0x6f8a48); Probe k auf Platz k + 1 (Probenliste) | Lautstärke 0.8; Bildschirme mit eigener Tonzeile (Garage, Karte) klingen wie die übrigen |
| Tyres | Banks `SKID_PAV` and `SKIDS_DRIFT`, class `FX_SKID` | see [Tyres](#tyres) |
| Fahrtwind | Bank `WIND_00` | nichts, siehe [Springs, tunnels, passing objects, wind](impacts-and-wind.md#springs-tunnels-passing-objects-wind) |
| Hits on walls and cars | Bank `IMPACT`, class `IMPACT_WORLD`, places 35 to 38 and 39 to 41 | see [Hits on walls and cars](impacts-and-wind.md#hits-on-walls-and-cars) |
| Scraping along a wall | Bank `SCRAPE`, class `SCRAPE_WORLD`, place 1 | see [Scraping along walls](impacts-and-wind.md#scraping-along-walls) |
| Nitro | Bank `Nitrous_00` bis Stufe 1, sonst `_01` (0x6f7fc4); Start und Ende folgen dem Brennen (0x5278e0); volume from the record of the car (CarTypeInfo+0x9c0, +0x06, 0x52776e) by its engine level (0x527220) | Platz 1 Schleife, 3 Zünden, 2 Ende |
| Schalten | `FX_SHIFTING_01` mit Index 1 beim Auskuppeln (0x528d70), 0 beim Einkuppeln (0x528f80); Namen `SHIFTING_SML/MED/MED/LRG` je Stufe (0x6f7fec) | Widerspruch offen: laut sound.md Abschnitt 4 wird die Klasse 0xa (Schaltbank) nie angefordert und die Schalttöne kommen aus der Motorbank; `FX_SHIFTING_01` steht aber nur in den `SHIFTING`-Bänken, deshalb werden diese gespielt. Index k auf Platz k + 1. Volume 21000 (0x6f4ef8) |
| Countdown | nichts gefunden: weder die Rennanzeige (0x4a8020) noch der Kamerawechsel (0x47ee50) noch der Rennzustand (0x434b50) rufen einen Ton | Menüton "hoch" für 3, 2, 1 und "Auswahl" für LOS |
| Motor | see [Engine sound](#engine-sound) | |

## Tyres

NFS-6937. `TyreSounds` (`engine/audio/tyre_sounds.*`), constants of Speed.exe 1.4 (US) from 0x52d010 and the tables 0x6b64b8 to 0x6b65b8.

The bank is `SKID_PAV` in a race and `SKIDS_DRIFT` in a drift race, from tyre level 2 on the one with a "2" (names 0x6f7f88). The class is `FX_SKID`. The left and the right side of the car each have an instance of the program, with one loop per sample.

| What the program gets | From |
|---|---|
| Wheelspin 0..1024 | slip along the wheel when it turns too fast, sum of both wheels of the side, mean of five frames |
| Slide 0..1024 | share of the grip in use above a limit for 0.15 s (drift 0.12 s), times the angle between nose and way and how much of the way goes sideways. The side the car slides to gets the full value, the other one half |
| Braking 0..1023 | slip across the wheel while the wheel is held, and driving backwards in a slide; only while a brake is pressed by more than 0.15 |
| Angle in degrees, speed in mph | the car |
| Volume | distance (0x6f4420: silent at 90 m in front, 80 m beside, 60 m behind). On the loose surfaces 8, 9, 14, 15 and 22 it is 0.35 of it (0x527f1c), once both wheels of the side are on it (0x52ce40) |
| Direction, drift race yes or no | place of the side, kind of race |

What comes out of it, from the player's files (`audio_tyre_samples`): place 1 sounds for wheelspin, 2 for braking. The slide starts at place 3 and moves to 4 as it gets stronger, in a drift race on to 5. At rest there is no slide sound, up to walking pace it is faint.

A wheel only slips in these numbers while its tyre slides, as in the original, so there is no dead zone. Tyre level 2 and 3 are heard from a lower share of the grip on (0.29 instead of 0.55).

The two sounds sit 10 m left and right of the car's centre of mass (0x6f8154, 0x52db90), and so do those of the road. The brake is taken from the pedal and the handbrake of the player.

Tests: `audio_tyres_*`, `audio_tyre_samples`, `audio_tyre_pitch` (`tests/test_tyre_sounds.cpp`), the nodes `audio_patch_*` (`tests/test_sound_modules.cpp`), damaged files `broken_engine_sounds`.

## Engine sound

NFS-6432. Every car plays two banks at once, `ENG` (engine) and `EXH` (exhaust) of its family and engine level, each with four loops. Addresses are from Speed.exe 1.4 (US).

Way of a sound: `RaceSimulation` -> `fill_engine_frame` in `app/race_sound_input.cpp` -> `EngineSounds::update` -> `EngineSound` per car (what the engine does) -> `PatchState` per bank (what the four voices do) -> `Mixer`.

### The mixing rules in the bank

The module in front of the samples is a list of node calls with copies between them, without a branch or loop. `SoundPatch` reads it as a wiring list and refuses anything else; it is never executed. Constants and curves are read from the player's file at run time, no table is in this repository.

| Part of the file | Place |
|---|---|
| Size of the module | +0x18 |
| Number of programs | +0x0a |
| Descriptor of the first program, the others follow it | +0x1c |
| In a descriptor: start of the program, template of an instance, its size (both with 0x18 bytes for the sound server in front of the cells, 0x64dc20) | +0x28, +0x2c, +0x30 |
| Classes: count, then per class the place of its descriptor (+4), the place of its name (behind 4 bytes) and a kind | +0x38 |
| List of the calls: count, offsets of the operands; the operand is an index into the node table 0x6e9ae8 | +0x30 |
| List of all cells that hold an address in the module | +0x34 |

A bank can hold several programs. `IMPACT` has two: first `IMPACT_SMOKABLE` (street props), then `IMPACT_WORLD`. The program is therefore chosen by the name of the class. In `ROADNOISE_00` both programs listen to the same class: a call goes to every program of its class (0x64bb20), and a parameter decides which of them stays. `SoundPatch::load` takes the number of the program for that.

Besides node calls and copies the programs of the tyres and the turbo have a few instructions of their own: a product of two cells, and the greater or the lesser of two values. The one jump in them only skips the copy that belongs to this comparison, so the program stays a list. Another instruction, only in `IMPACT`, sets the low byte of a cell to 0. The cell is 1 in a fresh instance and is the trigger of a random number. So it is a **start flag**: it holds for the first run of a sound, and the random pitch is drawn once.

| Node | Address | Does |
|---|---|---|
| 1 parameters | 0x64c660 | 4/5 engine speed 0..1024, 6/7 load 0..1024, 8/9 volume, 18 pitch (engine/exhaust) |
| 15 curve | 0x64cdd0 | reads a table with linear steps between its values |
| 17 select, 25 quotient, 31 difference, 35 product | 0x64cf90, 0x64d120, 0x64db50, 0x64d0b0 | integer arithmetic |
| 29 ramp | 0x64da70 | moves to its target within a given time (engine 150 ms, wind 200 ms) |
| 27 voice | 0x64d860 | sample, on or off, pitch (0x1000 = as recorded), volume (0..0x7fff, linear), 0x64d160 and 0x64d1e0. Its sample is chosen when it starts. One without a loop ends by itself, then the node gives 0. If asked to, it tells how many ms are left and played (0x64d730) |
| 0 released | 0x64c650 | 1 once when the game lets go of the sound (0x64dbb0), else 0 (`PatchState::release`, only used by the road noise so far, the others are held or cut) |
| 4 end | 0x64c690 | ends the instance as soon as its input is not 0 (`PatchState::ended`, the owner drops the sound). The engine banks end when family and level are not theirs, which our engines never tell them |
| 8 shuffle | 0x64ca80 | each trigger deals the next of a list of values in random order: none comes again before all have come, and never the same one twice in a row |
| 11 timer | 0x64cbd0 | 1 once, a given time after its start flag was cleared |
| 13 any of | 0x64cc60 | 1 if one of its inputs is not 0 |
| 16 delay | 0x64cef0 | gives its input as it was a given time ago, from a ring of past values |
| 30 capped sum | 0x64db20 | sum of any number of inputs up to a limit |
| 6 counter | 0x64ca00 | each trigger moves it by a step, round at both ends of its range |
| 7 random | 0x64ca50 | each trigger draws a new number from a range, until then the last one stays |
| 10 window | 0x64cb90 | 1 once when its input comes into a range, armed again in a second range |
| 12 latch | 0x64cc20 | has a list of triggers with a value for each. The first trigger that is set puts its value in, and it stays until the next one |
| 21 product, 22 sum | 0x64d070, 0x64d0d0 | of any number of inputs, the product with a scale |
| 28 wave | 0x64d960 | sine, square, saw or triangle with a length in ms. The engine wires a sine whose height stays 0, the drift banks of the tyres one that is heard |

What comes out of it, the same in all 32 banks:

- Places 1 and 2 are the engine **coasting** (overrun), 3 and 4 **under load**. The load fades between the two pairs along a cosine. The volume of each side follows its own curve over the engine speed.
- Within a pair the odd place plays the low speeds, **idle** included, the even place the **high revs**; the change between them is a curve over the engine speed.
- One pitch curve moves all four. The recording for high revs plays at half the pitch. C0U0 goes from 0.17 to 5.1 times the recorded pitch, C1U3 from 0.22 to 3.0.
- A voice whose volume is 0 is switched off and starts from its beginning later.

The sound server evaluates the nodes every 10 to 100 ms (0x651edf); here every 10 ms.

### What the engine does

`EngineSoundInfo` in `assets/car_parts.h`: 0x64 bytes per engine level in CarTypeInfo from +0x9c0 (0x526420). Speeds are 1/10000 of the highest engine speed. The original steps once per frame, here in fixed steps of 1/60 s.

| Rule | Address |
|---|---|
| Engine speed, throttle and torque of the car | 0x52c3f0 |
| Load is the mean of the throttle over ten frames | 0x527080, 0x584270 |
| Upshift (from 3000 on): load cut within 50 ms, speed falls, then starts above the real speed and joins it, with a push in volume | 0x526af0, 0x5292b0, 0x529530 |
| Downshift: speed falls, blip above the real speed with full load, falls again, joins the real speed; 0.7 times as long in first gear | 0x5293e0, 0x529530, 0x529a00 |
| Shapes of these movements: linear, slow start, slow end | 0x532670, 0x5326f0 |
| Volume: engine and exhaust fade against each other with the angle between camera and car, fixed value in the hood view | 0x529cd0, 0x52c140, 0x52e8c0 |
| Build-up: from 50 % of the highest speed (60 % from third gear on) both volumes grow under load, faster in low gears, and fall on the overrun | 0x529ea0, 0x529f50, 0x529fb0, 0x52a040 |
| Mixer category and distance | 0x526aa0 |

Opponents follow the same rules with these differences: load is 0 or 100, with half a second before it changes (0x523b30, 0x523c30); the engine speed is held for the first 300 ms of a shift (0x523990, 0x523a70); the angle is fixed (0x523560); their pitch gets a step of 500 out of 2000 per car, so that equal cars differ (0x5234c0), and the Doppler effect (0x52f030). They are heard up to 150 m ahead, 120 m to the side and 100 m behind (preset 0x6f4260, curve 0x52e26c, mix of the directions 0x52e380). The game keeps the engine of the player and one more in memory; opponents with another engine take turns with the two (0x51dec0, 0x523e00).

### Assumptions

- Distance and direction of an opponent are taken from the camera, its speed for the Doppler effect from the player's car. Which of the two points the original uses for the distance is not certain.
- The second engine in memory is the first other family among the opponents, with its highest level.
- The build-up is also applied to the opponents.
- Own values: width of the panning, limit of the Doppler speed.
- Nobody has compared it with a recording of the original yet.

Tests (`tests/test_engine_sound.cpp`): `audio_engine_patch_curves` (volume and pitch over engine speed and load in all 32 banks), `audio_engine_patch_values` (curve ends of C0U0, fade-in), `audio_engine_patch_damaged`, `audio_engine_shift`, `audio_engine_volume`, `audio_engine_distance`, `audio_engine_run_up` (24 s through the gears, writes `audio/engine_run_up.wav` next to the test program's folder), `audio_engine_opponents`.

## Revs before the start

NFS-6964. `StartRevs` (`engine/audio/start_revs.*`), one per computer car, laid over the engine state in `RaceSession::rev_engines`. Only the sound changes, the cars and the simulation idle on. Races between games have none.

What the original does (Speed.exe 1.4 US, 0x524240, only in the class of the computer's cars):

- It runs in the start scene and in the countdown. Engine speed and load follow one of two recorded swells, drawn at random each time.
- A swell lasts 4 or 6 s and has two or three blips. The needle goes from idle almost to the limit in well under a second, falls about half as fast or slower, is caught between a third and two thirds, rises again and in the end falls to idle. The load is near full while it rises and about a quarter while it falls.
- Between two swells the car idles for 0.5 to 1.8 s, later in the wait down to a third of that.
- One second before GO speed and load are led back to those of the car, by 300 of 10000 and 10 of 100 per frame.

Here the swells are not copied. Each is drawn anew: two or three blips, one of them to the top, the heights and the valleys at random within the limits in `start_revs.cpp`. Own rule: the first swell begins after a random part of a pause, in the original all cars begin in the same frame. The 60 frames per second behind the last step are a guess.

Tests: `audio_start_revs`, `audio_start_revs_heard` (`tests/test_start_revs.cpp`).

## Road, turbo, exhaust, traffic

NFS-6433. Addresses are from Speed.exe 1.4 (US). All of it goes the same way as the driving sounds: `fill_sound_scene` in `app/race_sound_input.cpp` -> `RaceSounds::update` -> `SfxPlayer`. The random numbers are the sounds' own (`audio/sound_random.h`), a race runs bit for bit the same with and without them.

| Sound | Bank and places | Trigger | Address | Code |
|---|---|---|---|---|
| Road noise | `ROADNOISE_00`, 5 to 12 loops, 13 to 16 stones on dirt | a wheel of that side is on the ground; the surface picks the loop, left and right apart, see [Road noise](#road-noise) | 0x52a890, 0x52cea0 | `road_noise.*` |
| Road transition | `ROADNOISE_00`, 1 and 2 onto and off surface 11 or 16, 3 and 4 onto surface 14 | the surface under a side changes while one of its wheels is on the ground. Leaving 11 or 16 comes before what lies ahead | 0x52adf0, 0x52cf20, 0x52a9c8 | `road_noise.*` |
| Turbo whistle | `TURBO_00` to `_02` by turbo level, plain or variant A to C by its brand, 1 loop | boost pressure, only with a turbo curve above 0. One second at its limit, then it falls to 59 % within two | 0x46ccc0 (pressure), 0x528830, names 0x6f8090 | `turbo_sound.*` |
| Blow-off | 2, above 75 % pressure 3 or 4 | the pressure falls by more than 0.2 per frame, mean of three frames | 0x528b60, 0x528470 | `turbo_sound.*` |
| Exhaust pops | `Sparkchatter_00` for engine level 0 and 1, `_01` above, 1 to 5 in turn | throttle below 30 % and engine speed above 2000 of 10000: first after 0.25 to 1.7 s, then every 0.05 to 1.5 s, shorter at low speed. Silent below 3000 | 0x527480 | `exhaust_pops.*` |
| Passing traffic | `ENV_COMMON`, 1 to 3 at random | a traffic car within 5 m and more than 25 m/s between the two, once in 3 s per car | 0x525480 | `traffic_sounds.*` |
| Horn | `ENV_COMMON`, 6 or 7, trucks and buses 8 | player faster than 25 m/s, an oncoming car within 30 m that has the player ahead of it: chance 30 %, certain after 5 s without a horn. 1.2 to 4 s long | 0x5251e0, 0x524bb0, 0x524f30, 0x524940 | `traffic_sounds.*` |

**Turbo** (NFS-6943). Sample, volume and pitch of whistle and blow-off come from the program in the bank, class `FX_TURBO_01` (0x6f81b0), started by 0x525aa0. What it is told:

| Parameter | Whistle | Blow-off |
|---|---|---|
| 0 kind | 0 | 1; above 75 % pressure 2 or 3, which mean the same to the program (0x52853d) |
| 1 volume 0..0x7fff | share of the pressure times the record at +0x00, after a second at the limit less along a cosine (0x528a18) | share of the pressure times the record at +0x02 (0x5284f5) |
| 2 pressure | share times 1024 (0x528ad2) | always 0xfff (0x528c07) |
| 3 direction | the car, seen from the camera (car +0x6c) | the same |
| 4 engine side 0..1024 | the angle between camera and car as for the engine (car +0x2ac, 0x52c140), `engine_side` in `audio/hearing.h` | the same |
| 5 engine speed 0..10000 | car +0x1f1c | the same |

The record is `TurboSoundInfo` (CarTypeInfo +0x9c0 + turbo level * 0x64), +0x10 is the pressure at which the whistle is at its loudest. Both volumes also fall with the distance to the camera (0x5283f0, preset 0x6f42d0): full up to 1 m, silent at 25 m ahead and behind and at 15 m beside. The whistle is told anew all the time, a blow-off once when it starts.

What comes out of it, the same in all three banks (`audio_turbo_samples`): place 1 whistles, louder with the pressure and the engine speed and higher with both. Place 2 is the blow-off, 3 or 4 the hard one: the program draws one of the two when it starts. The pitch of a blow-off rises with the engine speed. All of them are quieter when the front of the car faces the camera.

**Variant of the turbo bank** (NFS-6957). The brand of the turbo picks it. The shop offers five brands for each turbo level (FrontB chunk 0x34a0a, records of 16 bytes: path, level, number, count of brands, brands). Buying one writes a number into the car (0x50bce3 in the career, 0x50be93 outside of it; the byte is +0x0c of the saved car and +0x425 of RideInfo). The race limits it to 0 to 3 (0x51e2f3) and takes it as the row of the name table 0x6f8090, the turbo level is the column (0x521de9). In re-nfsu the brand is chosen on the page of the shop ([module-garage.md](../module-garage.md#brands-of-a-performance-part)), `Career::turbo_brand` keeps it.

| Brand (text `BRAND_NN`) | Number | Bank of level 1 |
|---|---|---|
| none, 6 | -1, 0 | `TURBO_00` |
| 20 | 1 | `TURBO_00A` |
| 22 | 2 | `TURBO_00B` |
| 46 | 3 | `TURBO_00C` |
| 50 | 4 | `TURBO_00C` |

The banks with a D lie in the game folder, but the table has no name for them: they are never played.

**End of a blow-off** (NFS-6957). The next one can only come when the sample has ended (0x528bc1, 0x528610) and the engine pulls again. The program sets the pitch when the sample starts and leaves it, so it sounds for its recorded length divided by that pitch.

**Headlight flash** (0x44c2e0, 0x429100, 0x429190): the original works out the times of a flash, but nothing of it can be seen or heard in 1.4. Its result, car+0x855, is read only by `Car::LightsOnForDraw` 0x5693b0 for the flares (0x56d8d0). Traffic returns 1 there without looking at it, and for racers the light is already at 1.0, where it is cut off. The horn of this path seems to go to an empty function (the call goes through the driver's table, which was not read). So there is nothing to build.

Assumptions:

- A turbo nobody chose a brand for counts as the brand that stands first on the page, 22, so it plays variant B. That is a turbo from a save before NFS-6962, one of the levels of the quick race, and one of `-tune`. The original leaves such a car at -1, the plain bank.
- The horn uses the reach and Doppler effect of the opponents' engines, the passing sound keeps the direction it started with.

### Road noise

NFS-6944. The surface of a side is the last one that both of its wheels stood on (0x52ce40). When it changes, the loop so far is let go and a new one starts.

Both programs of `ROADNOISE_00` get every call. The first one plays single sounds and ends at once in mode 0, the second one plays loops and fades out within 150 ms in mode 1. We start only the one that stays.

| Parameter | Value | Address |
|---|---|---|
| 0 sample | loops: 0 to 7, place 5 to 12. Transitions: 0 to 3, place 1 to 4 | 0x52b18d, 0x5247ad |
| 1 volume | 0..0x7fff, see below | 0x52ab78, 0x5247c6 |
| 2 pitch | 0..0x1fff, 0x1000 = as recorded | 0x52ab96, 0x5247e0 |
| 3 direction | a point 10 m beside the car | 0x52abb6, 0x5247fa |
| 4 mode | 0 a loop, 1 a single sound | 0x52b1a6, 0x52480f |
| 5 dirt | 1 on surface 8 or 9, else 0 | 0x52adb4 |

| What | Curve | Address |
|---|---|---|
| Volume of a loop | over speed: 0 at rest, 28000 at 60 mph, 32500 at 100, 24500 at 150, 18000 at 175 | 0x705818 |
| | times 1 + 0.01 per m/s of slip of the side, at most 1.15 | 0x6b6490, 0x6b6498 |
| | times 1 + 0.1 * mean share of the grip in use. Only on the left: on the right the original leaves the grip out and always takes 1.1 | 0x6b649c, 0x52d956 |
| | at most 32000, times the volume of the loop, in the hood camera times 8000 / 32768 | 0x6ccc78, 0x6f4ea8, 0x52ab3d |
| Pitch of a loop | from 1500 at rest to 4500 at 100 mph | 0x6b64b0, 0x6b64b4 |
| | times 1 + 0.01 per m/s of slip, at most 1.2, times 1 + 0.15 * mean share of the grip in use, at most 6000 | 0x6b64a0 to 0x6b64ac, 0x6ccbfc |
| Volume of a transition | 12000 for places 1 and 2, 24500 for 3 and 4, times 20000 / 32768 up to 12 mph, rising to full at 60 | 0x52ae60, 0x70589c |
| Pitch of a transition | 3600 up to 12 mph, 4400 from 60 on | 0x7058b8 |
| Distance of a running transition | full up to 20 m, silent from 90 m ahead, 80 m to the sides, 60 m behind, from the camera to the point beside the car | 0x6f4490 |

A transition sounds to the end of its sample. While it does, only its volume changes with that distance, pitch and direction stay as they began (0x52a890). A side holds one transition, a new one replaces it. The loops do not get quieter with the distance.

What the second program does with it (`audio_road_samples`, `audio_road_dirt`): a loop fades in and out within 150 ms. The direction shifts its pitch a little, so that the same loop left and right does not sound like one. On dirt two more voices take turns with stones: a random one of places 13 to 16, a little higher or lower each time, and the next one begins before the last one is over. Surface 9 has no loop (0x52cea0), so only surface 8 has stones.

If both sides are on the same asphalt, the second one to come onto it takes place 11 instead of 10.

A side can change its surface twice within the fade of 150 ms, so it keeps up to two loops that fade out beside the current one. On the courses driven by the autopilot (one race each) this happened 0 to 16 times, most on course 1002, never more than two at once.

Tests (`tests/test_road_noise.cpp`): `audio_road_*`, damaged files `broken_engine_sounds`.
