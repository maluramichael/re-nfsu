> [!WARNING]
> **Brand new and barely tested.** We are pushing hard to get this playable, so expect bugs, crashes and things that feel wrong.
>
> **How far can you play?** Probably the whole career, from the prologue to the finale. We have driven some of it by hand, but nowhere near all of it.
>
> **Testers and helpers wanted.** Do you remember how Need for Speed Underground felt? Drive a race next to the original and tell us what is off: the steering, the speeds, drift points, the opponents, or anything in your copy that looks or sounds different. You need your copy of the game, no code. [How to help with testing](https://github.com/maluramichael/re-nfsu/blob/master/docs/testing.md), or come and say hi on [Discord](https://malura.de/go/discord?ref=re-nfsu).

re-nfsu is a from-scratch engine for Need for Speed Underground (PC, 2003). You need your own copy of the game.

## New since 0.6.0

**A livelier city**
- Cones, signs, barrels and other street props fall over, fly and come back, with their own sounds
- People at the start line move, and the crowd cheers at the finish after a won race
- The start scene with camera cuts and rolling cars plays before the countdown (Enter skips it), and the computer's cars rev their engines
- After a race the won or lost scene plays at the finish line
- The freight train crosses 14th and Vine Construction and can wreck your car, the plane takes off at Terminal

**Opponents and traffic**
- Opponents drive on the racing lines of the original, with its speeds, pedals and steering
- They pass, block, draft and back out like in the original, and react to crossing traffic, hits and accidents
- Opponents in Quick Race are tuned to your car
- Traffic follows the street rules and the junctions of the original

**Driving**
- Walls, car crashes and resets behave closer to the original: cars slide along walls and no longer tip over in a crash
- Backing up with the wheel turned no longer stands the car on its nose
- A totaled car in a drag race loses windows and mirrors, and the pause menu shows the damage

**Sound**
- Tyres, road, wind, turbo, landing, bottoming out, tunnels, passing objects and scraping along walls
- Hits on walls, cars and the ground sound different by side and speed
- A blown engine and a totaled car are heard in drag races

**Career, garage and menus**
- The performance shop offers part brands (the turbo's brand picks its sound), and a level needs the one below it
- A bought part unlocks the decals of its brands, each with its own colour
- Ready-made cars and your career car are at the end of the car selection
- Car lists, reputation stars and menu fades as in the original
- Result times are written in the style of your language
- The drift display shows the right total at any frame rate, with the original colours

**Play together**
- Split screen: player 2 can change keys and controller, each half has speed blur, light trails and glow, and both share one track map
- Online: games of another version are listed in red, a running race stays registered, a slow track load no longer drops a player, and the reputation gets its track bonus
- After a network race the host can send an anonymous match report. It is off by default.

**Picture, display and extras**
- Your own music: a folder of MP3s instead of the songs of the game, with title and artist
- Road reflection and rear view mirror grow with the screen
- Optional darker picture of the Xbox 360 (launcher, Picture page, Gamma)
- Ctrl+F11 shows frames per second and, in a network race, the latency to each player
- Fixes for the setup on deep folders and for the uninstaller, and for short key presses getting lost at low frame rates

Network games connect copies of the same version only.

## Portable

No installer wanted? Unpack `re-nfsu-<version>-portable.zip` into a folder you can write to, start `re-nfsu-launcher.exe` and choose the folder of your copy of the game. Settings and saves stay in that folder, to remove it delete the folder.

## Not there yet

The loading screen with tips, the splash screen, cheat codes and a number of smaller menu and garage details. The full list is in [progress.md](https://github.com/maluramichael/re-nfsu/blob/master/docs/progress.md). Tried with automated runs, not yet by people: online play between two computers, split screen with two real controllers, and force feedback on a real wheel. The Linux programs were only tried with software rendering in containers, not on a real desktop or a Steam Deck. The Windows version is built for XP SP3, this state has not been run on XP hardware. The files are not signed.

Need for Speed Underground is one of the classics we are rebuilding. You can find all of them on [games.devnetik.de](https://games.devnetik.de).
