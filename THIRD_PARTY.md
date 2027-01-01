# Third-party sources

The shared engine code (log, test runner, scaling, menu, lobby server core, launcher) comes from [anvil](https://github.com/maluramichael/anvil) (Apache-2.0, same author), fetched by CMake on a fixed tag (`FetchContent_Declare(anvil ...)` in `CMakeLists.txt`). Through anvil the programs contain:

- [dr_mp3](https://github.com/mackron/dr_libs) by David Reid, the MP3 decoder, based on [minimp3](https://github.com/lieff/minimp3) by lieff (public domain or MIT No Attribution).
- [Archivo](https://github.com/Omnibus-Type/Archivo) by The Archivo Project Authors, the fonts of the launcher and of the internal menu on Linux (SIL Open Font License 1.1, text in `NOTICE`).
- [stb_truetype](https://github.com/nothings/stb) by Sean Barrett, which draws these fonts (public domain or MIT).

On macOS and Linux the engine uses [SDL2](https://libsdl.org/) (zlib license). The Linux archive has it linked into the programs and carries its license as `SDL2-LICENSE.txt`. The macOS app carries [sdl2-compat](https://github.com/libsdl-org/sdl2-compat) and [SDL3](https://github.com/libsdl-org/SDL) (both zlib license) with their license texts.

The following project was read to learn the file formats, names and much of the game's behaviour; the code here was written independently from that knowledge, and no code from it is included.

| Project | License | Used for |
|---|---|---|
| [need-for-speed-underground-browser](https://github.com/Caliko06/need-for-speed-underground-browser) by Caliko06, a browser port of the game | none stated | Documentation and notes on file formats, names and behaviour |
