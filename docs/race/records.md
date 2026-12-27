# Best times per track

The quick race of the original has no time trial mode. Its mode list (0x4b70c0) is circuit, sprint, drag, drift, lap knockout and free run; time trials exist only as career events ([zeitfahrten.md](zeitfahrten.md)). What it has is a record for every track, saved in the profile and shown in the track selection. That is built in `engine/game/race_records.*` and `FrontEndFlow::best_time_text`.

## Rules (Speed.exe 1.4)

| Point | Behaviour | Source |
|---|---|---|
| Table | 320 rows per profile: track, laps, direction, one value. A new profile starts empty | 0x7677b8, 0x41cf40 |
| Value | Best lap in ticks of 1/4000 s. Sprint and drag have one lap, so it is the race time there. Drift tracks keep the points of the race | 0x4a9e70 |
| When | Once after every finished race of the player, career and quick race alike, before the result pages | 0x423f56, 0x4ab900, 0x4a9fd0 |
| New record | Faster lap or more points than the row with the same track, laps and direction. A race without a finished lap is none | 0x4a9e70 |
| Shown row | Of the rows with 0 to 10 laps the one with the most laps, also when another is faster | 0x4bab90 to 0x4babee |
| Without a record | The value of the track table 0x34201: lap in ms +0x7c forward, +0x80 reverse, drift points +0x84 and +0x88 with "4 Laps" | 0x4bad3f, 0x4bada3 |
| Text | "Best Time: m:ss.hh", hundredths cut off. Drift: "POINTS: n (laps Laps)" | 0x4badda, 0x4baca5, 0x586580 |
| Locked track | The text is hidden | 0x4baeb9 |

The magazine rule 0x4aa0d9 reads the same fields of the track table the other way round (+0x80 forward). Both are kept as the original has them.

After the race the original does not mention a record. It stores a mark in the result row (+0x158), no code was found that reads it. The result page shows the best lap of the race, as before.

## Engine

- The profile file has one line `record track laps reverse value` per row. Older saves without them load as before, and a new career keeps the records.
- The record counts even if the event is started again from the menu after the race.
- `nfsu.exe -mode race` without a profile stores nothing, and neither does a jump with the teleporter.

## Open

- The original writes minutes and seconds with ' and " in some languages (0x586090), here it is the English form everywhere.
- Reverse races cannot be chosen in the menu yet, so only forward records are shown.
- `TrackLength` and `Sprint_BG_1` to `Sprint_BG_5` in the same function (0x4ba530): shown only on sprint tracks (mode bit 4), the length is +0x78 of the track table in metres, "%3.1f" km or miles. Not built.
- Read in the code and not compared with the running original.

Tests: `records_rules`, `records_saved_per_profile`, `records_in_track_selection`, `records_after_a_race`.
