# Known differences from the original

This page compares re-nfsu with the PC version of Speed.exe 1.4. The links lead to the notes behind each item. Hex numbers identify code or data in that version unless labelled as message IDs or file offsets. [Progress](progress.md) tracks automated tests separately.

## Not built

**Menus and garage**

- [Profile and main menu](frontend/hintergrundszene.md) initially show a stock Skyline in place of the tuned `FE_SKYLINE` (main menu constructor `0x4b2c30`).
- [Idle camera](frontend/hintergrundszene.md) always starts after 30 seconds. The 120-second delay when flag `0x735e7c` is set is missing (`0x4b0a48`).
- [Cheat codes](frontend/autowahl.md) cannot unlock cars, including the style rewards in list `0x737668`, kind 6.
- [Quick Race](frontend/quick-race.md) ignores the mode list shortcut to options (message ID `0x9089192b`, options screen `0x4b8e60`).
- [Car selection](module-garage.md#nicht-nachgebaut) opens performance tuning directly on C, skipping the Customize Ride hub (`0x4bd0c0`).
- [Quick Race tuning](module-garage.md#performance-in-customize-ride) shares one unsaved set of levels across cars. The original keeps levels per car (`0x5047db`).
- [Custom car presets](module-garage.md#store-and-restore-custom-car) omit the performance levels at slot offset `+0x2e0` (`0x4ac750`).
- [Regional car names](frontend/autowahl.md) stay at US values for INTEGRA, TIBURON and MIATA (`0x4c2b00`), including the [HONDA name for INTEGRA](module-garage.md) on the trade screen (`0x4c3341`).
- [Engine bay](module-garage.md#nicht-nachgebaut) geometry stays unchanged when the engine is tuned (slot 12 in the slot table at `0x6f0970`).
- [Hoods](module-car_visual.md#offen) ignore the attribute that hides the hood decal slot (`0x57ea80`, attribute `0xe80a3b62`).
- [New performance parts](module-garage.md#nicht-nachgebaut) have a mark on the hub and brand page. The overview lacks the bar that carries the mark (`0x5050d0`).
- [Part level icon](module-garage.md#new-parts-and-the-level-icon) stays bright while scrolling. The original halves its opacity for half a second (`0x4f9e60`).
- [Magazine covers](frontend/karriere-bildschirme.md#magazine) load `MAGAZINE_TEXTURES.BIN` at menu startup. The original waits until a cover is viewed (`0x51bad0`).
- [Cover car](frontend/karriere-bildschirme.md#magazine) ignores the slot 12 level increase selected by bit 1 at `+0x450` (cover constructor `0x513780`).
- [Loading tips](frontend/loading-screen.md) omit the garage condition at career offset `+0x1386` (`0x4dfa10`).
- [Pause confirmation](frontend/optionen-und-pause.md) uses the common restart prompt in split screen (`0x4cdcf0`) and ignores the online quit flag (`0x4cddb0`, `0x438a60`).
- [Menu messages](frontend/pakete-und-formate.md) lack `MsgR` responses 3 and `0x100` through `0x2c2`, including focus changes (`0x4f1040`, `0x500350`).
- [Menu broadcasts](frontend/pakete-und-formate.md) omit `Targ` recipients and special targets −1 through −6 (`0x4f0b00`).
- [Package responses](frontend/pakete-und-formate.md) in `PkgR` are ignored (`0x4f0bda`, `0x4f0d30`).
- [Menu objects](frontend/pakete-und-formate.md) lack embedded movie, model and multi-image drawing (`0x4f5640`).
- [Library references](frontend/pakete-und-formate.md) load as ordinary objects (`0x502840`).

**Driving and racing**

- [Nitrous](module-dynamics.md#offen) consumes a shot at ignition and keeps burning on release. With `0x7000e8` set, the original charges only for time held (`0x4654f0`, `0x431c99`, `0x465530`).
- [Launch grip](module-dynamics.md#offen) skips the race-state and post-reset grace checks (`0x479640`, `0x736194`, `0x4280a0`).
- [Handbrake](module-dynamics.md#offen) has no timed hold near standstill (`0x461a6d` to `0x461ac8`).
- [Power scaling](module-dynamics.md#offen) lacks the 0.4 multiplier selected by `car+0x86c` (`0x479160`).
- [Body forces](module-dynamics.md#offen) omit the speed brake and extra drag at `body+0x1e4` and `+0x1e8` (`0x585410`). Both are zero on stock cars.
- [Opponents](module-dynamics/opponents.md) ignore the bend ahead when picking a passing side with both cars on the line over 50 m apart (`0x45c0d0`, `0x5a6860`).
- [Airborne opponents](module-dynamics/opponents.md) lack the steering correction of up to 5° along the direction of travel when both front wheels lift (`0x45f2b4`).
- [Wrong way](race/rennablauf.md) skips the first warning's check for fewer than four grounded wheels (`0x430f80`, `car+0x3cc`).
- [Victory style points](module-garage/style-and-reputation.md#abweichungen) lack the second trigger when the race ends without crossing the finish line (`0x43c2ef`).
- [Free run](module-free-run.md) ignores the mode option at `0x78a337` read by `0x42edb6`.
- [Wheel centring](module-input.md) runs on the first wheel only and stops during films and loading. The original drives two wheels outside a race (`0x405980`, `0x405ba2`).
- [Wheel spring](module-input.md) uses menu strength in place of 7058 when the car flag at `[car+0x18]+0x21` is clear (`0x429620`).
- [Impact pulse](module-input.md) omits the final argument of 20000 (`0x41a8c0`).

**Cameras, display and sound**

- [Rear view mirror](module-camera.md#rear-view-mirror) shows no impact shake (`0x575040`).
- [Jump prediction](module-camera.md) omits the time offset for a prediction that begins in mid-air (`0x429cf0`).
- [Camera selection](module-camera.md#offen) reads the second set of rows at `+0xbb0` but never selects it when `0x7364a0` equals 3 (`0x47d680`).
- [Demo and replay cameras](module-camera.md) do not use the loaded random shake presets (`0x47e080`, `0x47e300`).
- [Race HUD](module-hud.md#offen) lacks the online widgets (`HudManager` at `0x4a8e40`).
- [Track map](module-hud.md#offen) holds the row for mode 10 but ignores its zoom flag (`0x5912b0`, `0x58f090`).
- [Nitrous flames and purge smoke](module-effects.md) have emitters, but races pass neither the burning state nor the countdown flag to them (`0x428dfe`, `0x428f3c`).
- [Car particles](module-effects.md) ignore the emitter's local transform at record offset `+0x30`, changing their origin and direction (`0x402ad0`, `0x569a00`).
- [Damage particles](module-effects.md#offen) never fire for radiator, engine, blown tyre or driving on a flat tyre (kinds 6 to 9, `0x569a00`).
- [Car detail](module-car_render.md) stays at the chosen starting level even at a distance (`0x56dc30`).
- [Upside-down cars](module-car_render.md#offen) cast no shadow. The original uses the absolute vertical component of the up axis (`0x56f020`).
- [City blocks](module-world_render.md#offen) load up front and stay in memory. The original updates the set as the camera moves (`0x444b50`).
- [Visibility](module-world_render.md#offen) stops at the placement box and skips the individual group box tests (`0x40c910`, `0x40db20`).
- [Lamp flares](module-world_render.md#offen) lack the branch that visits every list without a boundary polygon (`0x544f30`, flag `0x735550`).

**Paths unused by the shipped settings or data**

- [Loading tips](frontend/loading-screen.md) omit seven rows that never display on PC (`0x6fa290`, `0x4dfd70`, `0x4dfdc0`).
- [DriveCameraMover](module-camera.md#offen) is absent. The shipped selector chooses the cubic camera over this fallback (`0x42c670`, `0x489690`).
- [Drag camera](module-drag.md) keys never request tangent interpolation (`0x480310`) or wall checks (key flag at `+7`, camera update `0x48d3b0`). Both are omitted.
- [Road links](module-dynamics/opponents.md) ignore the branch closure byte at `+0xf`, zero on every track examined (`0x4628b2`).
- [Opponent actions](module-dynamics/opponents.md) omit PullOver, which the original opponent selector never requests (`0x4515c0`).
- [Hood and spoiler paint](module-car_visual.md) omit the extra layer for slots 35 and 36. The PC data contain no matching parts or textures (`0x5a9930`).
- [Sound banks](module-audio.md) lack 8-bit PCM and multichannel EA-XA decoding. Neither occurs in the banks examined (codec dispatch `0x6565d0`).

## Built differently on purpose

**Menus, input and profiles**

- [Control setup](frontend/optionen-und-pause.md) adds keyboard navigation, shortcuts for defaults and a one-key-per-action rule to the mouse interface.
- [Pause options](frontend/optionen-und-pause.md) offer Controller Setup directly and hide the race HUD while editing bindings.
- [Window Settings](frontend/optionen-und-pause.md) adds window mode, scaling, borders, VSync and renderer choices beside the original Customize page.
- [Jump camera setting](frontend/optionen-und-pause.md) snaps to 0, 64, 128, 192 or 255. The original adds or subtracts 64 from the current value and clamps the result.
- [Leaderboard](frontend/optionen-und-pause.md) uses one setting for both menus. The original checks a global option and a player bit.
- [Stability Control](frontend/optionen-und-pause.md) applies the displayed choice. The original pause handler always switches it off.
- [Drag controls](frontend/optionen-und-pause.md) expose Shift Assist and Stability Control alongside Damage and bind the clutch to X by default.
- [Wheel and gamepad](xp-build.md) use the first device with the engine's axis and button assignments.
- [XInput pads](module-input.md#devices) vibrate on impacts and rough surfaces. The engine assumes controller order matches XInput user numbers.
- [SDL wheels](module-input.md#devices) use sine waves for square pulses and can use hardware centring when a spring effect is unavailable.
- [Menu focus](frontend/pakete-und-formate.md) waits for the selected row to appear before lighting it up, even without a package response.
- [Garage name plate](frontend/spielerprofile.md) shows the car name when no player profile is active.
- [Reward choices](frontend/reward-screens.md) survive quitting the game midway through a choice. The original keeps the pending choice in memory.
- [Garage and reward cameras](frontend/hintergrundszene.md) use angles chosen for each part here, including on the [reward screen](frontend/reward-screens.md).
- [Trade-ins](module-garage.md) retain purchased part hashes and add their equivalents for the new car. The original stores most purchases by level and number.
- [Performance shop](module-garage.md) labels locked and owned levels and lets older saves fill gaps below an installed upgrade.
- [Preset confirmation](module-garage.md#store-and-restore-custom-car) accepts on the first press. The original starts on Cancel.
- [The extra F10 menu](module-menu.md) uses English labels, binds only primary keys and offers a career save. Profiles and other bindings use the game menus.
- [Linux](linux.md#open) ships as an archive for manual extraction with no desktop menu entry.

**Races and opponents**

- [Race timing](race/rennablauf.md) uses seconds internally. The original counts quarter-millisecond ticks.
- [Route distance](race/rennablauf.md) follows straight segments between nodes. Computer drivers also have a smoothed path.
- [Route tracking](race/rennablauf.md) can search the whole course at the edge of the local search window. The original advances at most one node per frame.
- [Reset points](race/rennablauf.md) skip nodes inside reset zones and nodes without road within one metre.
- [Reset position](race/rennablauf.md) uses a fresh 3D road lookup near the recorded progress. The original keeps the driver's road node from frame to frame.
- [Reset speed](race/rennablauf.md) stays zero for a stopped car. A reset on a course without a road network also preserves speed.
- [Type 2 resets](race/rennablauf.md) put computer drivers back on their line where available. Drag cars return to their lane at road height.
- [Falling out of the world](race/rennablauf.md) triggers a reset above 25 m/s downward with all wheels airborne and no road within 10 m below.
- [Stranded drivers](race/rennablauf.md) request a reset when they stay over 20 m from both the route and their line for a second.
- [Test driver](race/rennablauf.md) aims ahead and sets speed from curvature. The [time trial planner](module-traffic.md) looks ahead without traffic.
- [Career time trials](race/karriere.md) run as solo sprints with a time limit.
- [Launch and shift variation](module-dynamics.md) use a separate random state for each car so runs can be repeated.
- [Countdown](module-dynamics.md) holds computer drivers and the test driver on the handbrake without throttle outside drag races.
- [Opponent steering after a wall hit](module-dynamics/opponents.md) adds up impacts across walls. The original keeps a sum for each polygon.
- [Drag steering](module-drag.md) aims ahead with yaw damping and compensates for the steering dead zone.
- [Drag lane changes](module-drag.md) test walls along lanes projected onto the route. The original uses a restriction table on tracks 1206 and 1214 (`0x6ee1e8`).
- [Drag opponents](module-drag.md) plan across lanes, weighing traffic, rivals, walls and props. The same planner handles the [train on 1201](module-dynamics/opponents.md) in place of `PickRouteToAvoidAnimation` (`0x454930`).
- [Drag launches](module-drag.md) vary the target rpm and use full throttle below 8 m/s in Quick Race. Career races keep the event's throttle limit.
- [Drag opponents in top gear](module-drag.md) stay just below the redline to protect the engine.
- [Drag resets](module-drag.md) keep engine heat and return the car to its lane. Stuck opponents can reset too.
- [Optional drag track line](module-drag.md) uses a thin line with the player on the left and rivals on the right.
- [Broken lamps](module-drag.md) can go dark on a totaled car. The default keeps them lit as in the original.
- [Traffic](module-free-run.md) follows the engine's lane rules at branches and considers every usable spawn point, including those outside the route.
- [Style scoring](module-garage/style-and-reputation.md) applies the original thresholds to the engine's contact impulses.
- [Hang Time](module-garage/style-and-reputation.md) ends without a reward on reset so a fall through the world earns no points.
- [Network games](module-net.md) use their own lobby and race protocols. The original service's accounts, chat, friends and rankings are absent.
- [Online player numbers](module-net.md) start with the host at zero and follow join slots. The original draws them at random.
- [Network race setup](module-net.md#assumptions) leaves out traffic and computer opponents and ignores the over-car switch.
- [Remote cars](module-net.md#the-other-cars) use full physics and snap into place for errors over 10 m. The original uses simplified physics.

**Contacts and street props**

- [Ground lookup](module-collision.md) returns the highest surface below the limit. The original takes the first qualifying hit in cache order.
- [Collision geometry](module-collision.md) is decoded up front. Point queries use one cell, duplicate polygons are sorted out and sweeps need no 30 m subdivision.
- [Ground queries](module-collision.md) separate the search up to 1 m above the point from the unrestricted height lookup and skip nearly vertical planes.
- [Cars against walls and cars](module-dynamics/contacts.md#contact-search) use separating axes and move apart after the step. The original uses GJK and stops at impact.
- [Contact counts](module-dynamics.md) count resolved hits per step for reset state and timing. The original counts collision pairs.
- [Fixed bodies](module-dynamics/contacts.md) include cars without a rigid body in the original. Every car here has a rigid body.
- [Car hits on street props](module-street-props.md) are traced back along relative motion after the step.
- [Prop support](module-street-props.md) uses the centre of the prop to choose the side of a polygon, even when no push was needed.
- [Prop contacts](module-street-props.md) process cars and other props separately from the track. The limit of 20 contacts per frame applies per prop.
- [Flat props](module-street-props.md) can turn differently when several corners are equally close to the road and the solver picks a different one.
- [Prop collision search](module-street-props.md) considers polygons within 1 m of a corner.
- [Lost props](module-street-props.md) disappear after falling 100 m where there is no road.

**Cameras, graphics and sound**

- [Jump shots](module-camera.md) stop or never start when blocked or looking down more than 45°. Below 60% visibility the chase camera redraws the frame.
- [Jump camera at forks](module-camera.md) takes the nearest road node when the shot starts. The original blends across branches.
- [Camera shake and noise](module-camera.md) use a view space with Y pointing up. Shake follows wall correction here, which can change the pitch.
- [Camera clearance](module-camera.md) uses sweeps and sphere contacts and estimates car size from its dimensions.
- [Mirror layout](module-camera.md#rear-view-mirror) stays inside a centred 4:3 HUD on a wide screen. The original stretches it.
- [Camera](module-camera.md) and [particle effects](module-effects.md) use library sine in place of the game's polynomial.
- [Car lighting](module-car_render.md) rotates the quadratic lighting polynomial into each part's coordinates. The original builds lighting separately for each wheel.
- [Car skins](module-car_render.md) get mipmaps by averaging 2×2 texels after painting.
- [Car meshes](module-car_render.md) and [city meshes](module-world_render.md) draw opaque groups before translucent groups. The original sorts by effect.
- [Car reflections](module-car_render.md) share one depth buffer across all six cube faces.
- [Shadow height](module-car_render.md) starts at wheel contact with 2 cm of slack. The original measures from the car origin, so even a parked car has a paler shadow.
- [Shadow projection](module-car_render.md) uses the four inner ground planes for height and the wheel plane without ground data.
- [High-detail shadows](module-car_render.md) outline a convex footprint with a fading edge in place of the projected silhouette.
- [Brake discs](module-car_visual.md) follow the car detail setting. The original uses level A in menus and B in races.
- [Rims](module-car_visual.md#offen) keep their model size. The garage filters by tyre size, while presets and the command line use the requested rim.
- [Scenery visibility](module-world_render.md) tests placement boxes directly in place of the bounding tree in chunk `0x34104`.
- [Headlights](module-world_render.md) select objects in the light cone directly in place of the separate view 8 list.
- [Road reflections](module-world_render.md) keep the render target for the track and sample black when an effect would read from the target being drawn.
- [Surface effects](module-effects.md) use the first grounded wheel's surface for passing over a surface and landing. The original queries below the car.
- [Opponent sound](module-audio/driving.md) uses a chosen stereo width and limits Doppler speed to 120 m/s.
- [Audio streaming](module-audio.md) scans chunks to reach a new stream and decodes under the mixer lock. Slow storage can exhaust the audio buffer.

## Not known

These questions concern the original. Where the engine needs an answer to run, the entry gives its current assumption.

**Menus and input**

- [Profiles](frontend/spielerprofile.md#offen) have two grey bars at the bottom right. Does the original hide them?
- [Driver Profile](frontend/spielerprofile.md#offen) can appear once in the main menu with Create and Load (`0x4b325a`). What triggers it?
- [After losing the prologue](frontend/karriere-bildschirme.md), does the original also return to the main menu?
- [Keyboard setup](frontend/optionen-und-pause.md) uses English key names. Where does the original get its labels and how much keyboard input does it accept?
- [Controller Setup](frontend/optionen-und-pause.md) knows how to return to pause options (`0x4159a0`). How does the player get there in the original?
- [Initial settings](frontend/optionen-und-pause.md) assume km/h, Far, 90% volume, jump camera 128 and a 3D map. The observed Close camera may be a saved choice.
- [Leaderboard](frontend/optionen-und-pause.md) has two switches in the original. Does the main menu control the global one?
- [Quick Race](frontend/quick-race.md) has a direct options message. Which key sends it, and do the screens match a running copy?
- [Trade-in](module-garage.md) assumes car table order, Cancel selected first and the incoming car on both performance pages.
- [Vinyl selection](module-garage.md#nicht-nachgebaut) returns to the layers after installation. Does the original?
- [Magazine cover](frontend/karriere-bildschirme.md#magazine) data can raise the engine bay level. Does this visibly change the cover?
- [Idle orbit](frontend/hintergrundszene.md) starts its vertical cycle at idle entry. Does the original use total elapsed time?
- [Menu and HUD colours](frontend/pakete-und-formate.md) assume BGRA and ordinary modulation. The PC renderer's channel order and colour scaling remain uncertain.
- [Menu coordinates](frontend/pakete-und-formate.md) assume a flat 640×480 screen with a centred origin and Y pointing down.
- [Menu draw order](frontend/pakete-und-formate.md) puts greater depth first and later objects first on ties.
- [Menu groups](frontend/pakete-und-formate.md) pass colour and size to children. Does the original do both?
- [Menu animation](frontend/pakete-und-formate.md) treats bit 0 of `Sh` as a loop flag.
- [Button focus](frontend/pakete-und-formate.md) runs highlight scripts directly without a message handler and wraps to another visible button at the edge.
- [Force feedback](module-input.md) needs the meaning of the car flag for the 7058 spring and the pulse argument 20000. Direction and strength on a real wheel remain unconfirmed.

**Driving and scoring**

- [Time trials](race/zeitfahrten.md) have winning input sequences. Can a player meet the limits with traffic and the current physics?
- [Race records](race/records.md) follow the code. Do the saved times and selected rows match a running copy?
- [Reset protection](race/rennablauf.md) assumes a two-second lockout for both manual and automatic resets.
- [Reset zones](race/rennablauf.md) cut across some routes, including 1102 and 1107. Does the original guard every crossing with barriers?
- [Zone selection](race/rennablauf.md) interprets `0x78a2ec` and the opponent's corresponding choice as direction.
- [Track data](race/rennablauf.md) leave zone types 4, 5, 8 and 9 and TrackInfo offsets `+0x68`, `+0x6a`, `+0x74` and `+0x7c…+0x98` unexplained.
- [Traffic](module-traffic.md#offen) still needs the mode of parked cars and the caller of `0x583c00`.
- [Traffic branches](module-free-run.md) follow lane paths. How does the original choose a branch in `0x4563d0`?
- [Standing starts](module-dynamics.md#offen) need a stock game comparison for the tuned Skyline's acceleration and the small speed oscillation at rest.
- [Opponent starts](module-dynamics.md) use no throttle in the road countdown. Do the original drivers rev their engines?
- [Physics rounding](module-dynamics.md) assumes truncation for `_ftol_nocw`.
- [Reverse wheel slip](module-dynamics.md) assumes the brake switch allows the reduction to 15% torque.
- [Suspension stops](module-dynamics.md) assume `0x47ac00` returns zero during a race.
- [Third damping mode](module-dynamics.md#offen) applies a fixed −25 at `0x479510`. What sets `0x78a346`?
- [Handbrake timer](module-dynamics.md#offen) has a reader at `0x461a6d`. What starts it?
- [Performance classes](module-dynamics.md#offen) need reference values from the original for the same cars and parts.
- [Wall impacts](module-dynamics.md#offen) may require repeated impulses at several contact points.
- [Track collision](module-collision.md) leaves polygon flags 1 and 8 partly unexplained. The wall slope cutoff is an estimate.
- [Drag damage](module-drag.md) starts enabled. The original default is unknown.
- [Drag racing](module-drag.md) needs a comparison of times, lane changes, engine heat in top gear and heat after a reset.
- [Drag instruments](module-drag.md) use a measured 90° needle arc, inferred dial thresholds and chosen idle and blue shift-light colours.
- [Drift scoring](drift/punkte-rennablauf-hud.md) leaves the flag at `[car+0x1c]+0xd` and the reset of `zone+0x1a` unexplained.
- [Drift impacts](drift/punkte-rennablauf-hud.md) need the exact flags for collision kind 3 and the original impulse unit.
- [Second drift counter](drift/punkte-rennablauf-hud.md) runs at `0x42f650`. No reader in the standings or HUD is known.
- [Drift zones](drift/punkte-rennablauf-hud.md) have five values at `+0x80…+0x90` with no known use in scoring.
- [Drift results](drift/punkte-rennablauf-hud.md) leave two questions open. Is the Quick Race score factor 1.0, and do the results combine style and drift totals?
- [Drift HUD](drift/punkte-rennablauf-hud.md) still needs the reader of the reset countdown at `DriftManager+0x28` and the writer of `HUD+0xa4`.

**Camera and HUD**

- [Crash camera](module-camera.md) clears its crash flag once all wheels are down and half a second has passed since impact. The original clearing condition is uncertain.
- [Camera frame](module-camera.md) uses the car position for `car+0x50` and estimates minimum clearance from the larger half-dimension plus 0.7 m.
- [Impact shake](module-camera.md) may pitch in the opposite direction because the vertical view axis differs.
- [HUD packages](module-hud.md) assume a quaternion convention, visibility per object and no draw for images without a resource.
- [Map blending](module-hud.md) assumes double modulation and perspective correction. Does the original show the same bright rectangle?
- [Map rotation](module-hud.md) puts the camera's forward direction at the top. The exact camera axes used by `0x5910f0` are uncertain.
- [Map markers](module-hud.md) follow the inverse map transform and point along the car. The original matrix at `0x58f640` is unresolved.
- [Gauges](module-hud.md) assume `0x42ebb0` enables the speedometer and the car's turbo flag selects the turbo display.

**Cars, scenery and sound**

- [Wheel lighting](module-car_render.md) needs the exact brake and rim constants and the lighting transform for exhausts and plates.
- [Light normalization](module-car_render.md) assumes the RGB switch at `0x735540` stays off.
- [Paint skin](module-car_visual.md) uses part RGB and the door line's alpha. Its [size](module-car_render.md) follows the door line texture.
- [Car materials](module-car_render.md) assume source alpha blending and a default material with only minimum diffuse light for unassigned groups.
- [Texture flags](module-car_visual.md) assume `+0x55 = 1` means cutout. The exact blend modes for ordinary car textures with `+0x56` equal to 2 or 6 are unclear.
- [Shadow texture](module-car_render.md) assumes clamp addressing for flag `+0x51 = 2`.
- [Reflection cameras](module-car_render.md) assume the viewer's position, Direct3D cube face directions and clipping at 0.5 and 3000 m.
- [Wheel transforms](module-car_render.md) use hub position, track width, local steering and spin axes and a turn for the left wheels. The original matrix construction is unknown.
- [Brake discs](module-car_visual.md) assume a mirrored left side.
- [Exhaust and plate markers](module-car_visual.md) map local X onto negative marker Z. The original rotation angle is uncertain.
- [Stock plates](module-car_visual.md) use the default PLATES part for tuners. Is this always the original choice?
- [Traffic paint](module-car_visual.md#offen) leaves CARSKIN unchanged. Does the original leave slot 30 empty?
- [Crowd height](module-crowd.md#open) follows the line for all spectators. Does the original adjust each figure to the ground?
- [Road reflections](module-world_render.md#offen) assume the same flip for cars as scenery and may shift when the window is wider than 4:3.
- [Street lamps](module-world_render.md#offen) need reference images for inclined lamps on 1001 and flare types other than 0, 7, 8 and 9.
- [Texture animation](module-world_render.md#offen) and UV scrolling use elapsed time since loading. The initial counter phases are uncertain.
- [World detail](module-world_render.md#offen) leaves the use of quality mode 1 and flags `0x01` and `0x100` unresolved.
- [Scenery references](module-validation.md) include model hashes absent from the same stream. Are these references to another file or sentinel values?
- [Unidentified car textures](module-validation.md) may be generated at run time like the known skins.
- [Speed blur](module-effects.md) assumes the camera basis points right, up and forward.
- [Tyre effects](module-effects.md) use longitudinal and sideways contact speed in m/s for slip. Which wheels the original excludes from spray is uncertain.
- [Collision effects](module-effects.md) interpret the impulse in tonne-metres per second.
- [Flare colour and fade](module-effects.md) assume RGB order, the light axis toward the eye and a fade over squared distance.
- [Particles](module-effects.md) assume a 60 Hz world step, an observed random seed, separate transforms for points and directions and a particular quad diagonal.
- [Glass effects](module-effects.md#offen) cover lights and windows. Which other kinds from 14 to 28 fire in the original?
- [Opponent engines](module-audio/driving.md) use camera distance for volume and player-car distance for Doppler. Which reference does the original use?
- [Engine banks](module-audio/driving.md) use the highest-level opponent engine outside the player's family, taking the first on ties. The original selection rule is uncertain.
- [Engine sound](module-audio/driving.md) builds up under load for opponents too. Does the original apply this to every car?
- [Audio mixing](module-audio.md) clamps and truncates to 16 bits. The original rounding and the match to a recording remain unverified.
