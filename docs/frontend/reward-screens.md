# Unique parts, reward screens and the movies between them

What the original (Speed.exe 1.4) does after a won career event, and how the engine does it. Rules: `engine/game/reward_parts`, screens: `engine/frontend/reward_screens`, flow: `engine/frontend/front_end_flow` (`open_reward`, `press_reward`, `take_reward`), after the race: `app/post_race.cpp`. Tests: `tests/test_reward_parts.cpp`, `garage_movie_in_real_game_flow`.

## Order after a race

`0x4ab670` decides, `0x4c72d0` goes on after a reward screen:

1. Event of kind 2 won: TJ's screen `MU_UG_JunkmanGiveth.fng`. Event of kind 3 won with a part of level 4 (`0x5a0320`): Samantha's screen `MU_UG_SamanthaGiveth.fng`.
2. The movie of the event (`MU_UG_NewCareerExtroFMV.fng`), won or lost.
3. A magazine that waits (`MU_UG_MagazineGiveth.fng`), then the hub.

| Event | Who | Offer |
|---|---|---|
| 7, 26, 97 | TJ (Junkman) | performance paths of the reward categories 16 to 24 that are unlocked at level 4 and not taken yet |
| 15 | Samantha | 3 hoods |
| 47 | Samantha | 5 rims, one size per model: the largest that fits the tyres of the car |
| 68 | Samantha | the vinyls SAMANTHA CUSTOM 1 to 10 |
| 77 | Samantha | spoilers, without the brand `NOHATCHBACK` for the three hatchbacks |
| 111 | Samantha | 2 wide bodies, then the movie `16_RES` |

One part per event. What is left of TJ's parts is offered again at his next event, Samantha's are gone. Walkthroughs of the time list the same events and the same five rims.

## The screens

- First a text lies over the page. The first Accept takes the groups `BorderFade`, `blue_menu_backing` and `button` away (`0x4c74d0`, `0x4c8900`). Until then left and right do nothing.
- Left and right move the row, it ends at both sides. A key that moves nothing makes no sound. There is no way back.
- Accept asks "Would you like to choose this part?" (`GenericDialog.fng`, focus on OK).
- Samantha's marked part is on the car (`0x4c85b0`). A vinyl takes all other vinyls off, a hood takes hood vinyls off.
- OK owns the part and fits it, saves and leaves (`0x4c7360`, `0x4c8720`). A `NOHATCHBACK` spoiler also brings the third spoiler of the car, which every car has (`0x5a2620`).
- Speech: `0x4c6c00` (TJ) and `0x4c76d0` (Samantha), cues `junkman <event>` and `samantha <event>`.

A Junkman part counts on top of the installed level of its path (`UpgradeSpec::junkman`). Every car of a career race gets levels and Junkman parts of the player (`0x57f75d`).

## Wide body in the garage

VISUAL, BODY has a seventh entry as soon as one wide body is owned (`0x5056c0`). While one is on the car, front bumper, rear bumper and side skirt show the lock and refuse (`0x506db0`, `0x506f30`). The list then begins with the stock body, which takes the wide one off (`0x507540`).

## Movies

- First visit of the garage in a career: `04_GUM_S` before `MU_Garage.fng` (hub `0x4eb05e`, `MU_UG_NewCareerFMV.fng` `0x4e8180`). The byte `[0x76026f]` remembers it.
- Prologue won: `02_FAN` with `_S` while the driver has no career car, else `_E` (`[0x76026c]`, set when a car is bought, `0x5a2540`).
- All others are named by the event (before, won, lost).

## Different here

- The open choice is saved (`reward <event>`), so closing the game on the reward screen does not cost the part. The original keeps it in memory only.
- The camera looks at the kind of part with the angles of our garage, not with the original's table (assumption).
- The value bars are off, as in the garage.
- Save game lines: `junkman` (one digit per path), `garagemovie`, `reward`. Older saves load without them.
