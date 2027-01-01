> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably the whole career, from the prologue to the finale. We have driven some of it by hand, but nowhere near all of it.
>
> **Testers and helpers wanted.** Do you remember how Need for Speed Underground felt? Drive a race next to the original and tell us what is off: the steering, the speeds, drift points, the opponents, or anything in your copy that looks or sounds different. You need your copy of the game, no code. [How to help with testing](https://github.com/maluramichael/re-nfsu/blob/master/docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-nfsu).

re-nfsu is a from-scratch engine for Need for Speed Underground (PC, 2003). You need your own copy of the game.

## New since 0.7.0

**Menus and garage, closer to the original**
- Turn the garage car with the mouse, the mouse wheel leaves the view of a part, help texts follow the pointer
- Customize Ride has the Performance entry and the Restore and Store Custom Car pages with ten slots
- Performance parts come with their brands also outside the career, and each car keeps the brand of its turbo
- The garage marks what your last race unlocked and shows the level of parts, rims, vinyls and decal zones
- Restart and Leave Race in the pause menu ask first, and the HUD page shows only the options of the running race
- The title splash screen is in the start sequence
- The road behind the menu slows down while you choose rims or paint
- The word Laps sits right beside the lap number on open routes

**Sound**
- The garage, car lists, first career car and EA Trax have their own menu sounds
- The song popup and the EA Trax screen show the album of each song
- Hits on the roof and floor and scraping along the road are heard

**Driving and racing**
- The car body now touches the road: roof, sides and floor
- Drag opponents keep to the throttle limit of the event, as in the original

**Picture and extras**
- Car lights show in the wet road and in the paint, the menu road included
- The car's shadow grows and fades with its height in a jump
- Nitrous fired before the start blows off
- A centring spring for force feedback wheels in the main menu
- Force feedback wheels now work on macOS and Linux
- A portable zip for Windows beside the setup

Network games connect copies of the same version only.

## Portable

No installer wanted? Unpack `re-nfsu-<version>-portable.zip` into a folder you can write to, start `re-nfsu-launcher.exe` and choose the folder of your copy of the game. Settings and saves stay in that folder, to remove it delete the folder.

## Not there yet

The loading screen with tips, cheat codes and a number of smaller menu and graphics details. The full list is in [progress.md](https://github.com/maluramichael/re-nfsu/blob/master/docs/progress.md). Tried with automated runs, not yet by people: online play between two computers, split screen with two real controllers, and force feedback on a real wheel. The Linux programs were only tried with software rendering in containers, not on a real desktop or a Steam Deck. The Windows version is built for XP SP3, this state has not been run on XP hardware. The files are not signed.

Need for Speed Underground is one of the classics we write fan engines for. You can find all of them on [games.devnetik.de](https://games.devnetik.de).
