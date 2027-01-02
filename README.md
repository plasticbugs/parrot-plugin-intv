# Intellivision

Plays Intellivision games on the ColecoVision. The console's controllers are the Intellivision's hand controllers.

## Controls

- Stick: the disc, in 8 directions
- Left fire: the top side buttons
- Right fire: the lower left side button
- Both fire buttons: the lower right side button
- Keypad: the keypad, with \* as Clear and # as Enter
- Controller 1 is the left hand controller and controller 2 the right one
- RESET, or both fire buttons and \* held for 2 seconds: back to the cart's menu

A USB pad works as a hand controller too:

- Left stick: the disc, in all 16 directions
- D-pad: the disc, in 8 directions
- Bottom face button: the top side buttons
- Right face button: the lower left side button
- Left face button: the lower right side button
- Top face button or Start: Enter
- L or Select: Clear
- R: 0
- Select and Start held 2 seconds: back to the menu

A USB keyboard is the ECS's keyboard. Backspace is its left arrow.

Pads and keyboards need a powered USB hub between them and the cart, because the cart can't power them.

## ECS BASIC

Open the ECS ROM file in `/Intellivision` (No-Intro names it "[BIOS] Entertainment Computer System EXEC-BASIC"), and the ECS starts with no game plugged in. Press any key on the controller's keypad, then 1 and # to start BASIC. You can type with a USB keyboard.

## The card

- Games go in `/Intellivision`, as `.int`, `.bin` or `.rom` files, or zipped.
- A large `.bin` game comes with a `.cfg` file, which says where its parts go. Keep the two together with the same name, as `Game.bin` and `Game.cfg`, or zip them together. If a game needs its `.cfg` and it isn't there, the screen says so.
- Games that save to their own cartridge (JLP flash) save to the card instead, in a `.sav` file next to the game. Wait a second after a save before you switch the console off.
- `/BIOS/exec.bin` (8K) and `/BIOS/grom.bin` (2K) are the Intellivision's EXEC and GROM. Every game needs them.
- `/BIOS/ECS.bin` (24K) is the ECS's ROM, for the games that need the ECS, such as World Series Major League Baseball.
- `/BIOS/ivoice.bin` (2K) is the Intellivoice's ROM. With it, the games that talk have their voices: B-17 Bomber, Space Spartans, Bomb Squad, TRON Solar Sailer and World Series Major League Baseball. Without it, they play with no voice, as on an Intellivision with no Intellivoice.
- MAME's file names work in `/BIOS` too: `ro-3-9503-003.u21` for the GROM, `ecs_rom.20`, `ecs_rom.70` and `ecs_rom.e0` for the ECS, and `sp0256-012.bin` for the Intellivoice.
- File names can be in capitals or lowercase, so `ECS.BIN` and `ecs.bin` both work.

## What's different

- While a game is talking, the console's sound chip plays the voice and the game's sounds together. The picture can update less often then. The voice starts about 0.06 seconds after the game asks for it.
- The Intellivision's 160 pixels across are 240 on the console, each pair of pixels as three. Where 8 pixels in a row of the background have more than two colours, some take a colour next to them.
- The Intellivision's eight moving objects are the ColecoVision's own sprites, so they keep their colours over any background. The ColecoVision shows four sprites on a line. When a game needs more, the extra ones are drawn into the background.
- Tan and grey are both the console's grey.
- With the ECS, its sound chip and the Intellivision's share the console's three tones and one noise, so the loudest play.
- The ECS's music keyboard isn't there.
- `.luigi` files, Cuttle Cart 3 `.rom` files and games made for the LTO Flash's memory mapper don't work.

## Credits

- The Intellivision, from MAME 0.288: the CP1610 by Frank Palazzolo, the console and its STIC by Nathan Woods and Frank Palazzolo, the ECS, the Intellivoice and the controllers by Fabio Priuli, the AY-3-8914 by Couriersud, the SP0256 by Joseph Zbiciak and Tim Lindner. BSD 3-Clause: <https://github.com/mamedev/mame>
- The picture encoder, from the NES plugin, by the Parrot Cart contributors, LGPL 2.1: <https://github.com/plasticbugs/parrot-plugin-nes>
- The AY sound on the SN76489, from the MSX plugin, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-msx>
- The samples through the SN76489, from the Parrot Cart arcade plugins, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- Parrot Cart plugin template and SDK, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-template>
- TinyUSB, by Ha Thach and contributors, MIT: <https://github.com/hathach/tinyusb>
- Raspberry Pi Pico SDK, BSD 3-Clause: <https://github.com/raspberrypi/pico-sdk>

Intellivision is a trademark of its owner. This plugin isn't made or approved by them.

## License

BSD 3-Clause, with the picture encoder under the LGPL 2.1. Source: <https://github.com/plasticbugs/parrot-plugin-intv>

## Building

```sh
cmake -B build -G Ninja -DPICO_SDK_PATH=$HOME/pico-sdk
ninja -C build
```

That makes `build/INTV.CVP`. Copy it to the card's `/PLUGINS/SYSTEMS`.

## How it works

- `src/cp1610.inc` is MAME's CP1610, and `src/intv.c` its Intellivision: the STIC, the AY-3-8914's registers, the hand controllers and the ECS, run a frame at a time with `lib/sched`.
- `src/cart.c` lays a game file out in the Intellivision's memory. A No-Intro `.int` has no memory map, so the games whose map their size doesn't give (Treasure of Tarmin, World Series Major League Baseball, Body Slam! and others) are in a table from MAME's software lists, by CRC. A `.rom` file has its own map.
- Large and homebrew games can have more than flat ROM (`intv_ext_t` in `src/intv.h`): RAM of 8 or 16 bits, the Intellicart's banks, 4K pages flipped as the ECS does, and JLP's RAM, multiplier, divider, CRC and random numbers. A `.rom` file's tables or a `.cfg` file says which. MAME has none of this for a plain file, so it is written from the documents below. What they don't say (a JLP divide by zero, for one) is a guess, and the code says so there.
- A `.rom` can't say that it wants JLP's RAM, as far as those documents go. If nothing else is at $8000-$9FFF, the RAM comes on when the game first writes there.
- Games up to 52K are in RAM, and bigger ones in the cart's PSRAM, read through its cache. A `.bin` can be up to 2 MB, all that 16 pages of 64K words can hold. On the ARM model (`test/bench.c`), Antarctic Tales takes the same time from either.
- JLP's flash is kept in memory, and the rows a game changes go to its `.sav` file half a second after the last change, or on the way back to the menu. The file is a 512-byte sector with `INTVJLP1` and the number of rows, then the rows, 96 words of 2 bytes each, low byte first. A `.sav` that isn't like that is left alone, and the screen says that saves will be lost.
- `src/intvcv.c` puts the STIC's picture on the console with `lib/nescv`, and the AY-3-8914 on the SN76489 with `lib/ay2sn`, the 8914's envelope field turned into an AY-3-8910's volume.
- `src/intvspr.c` makes the STIC's moving objects the console's sprites, at the same places as their pixels in the picture, with the parts behind a card cleared. Where a line would need more than four, the one that loses the fewest colours goes into the picture and stays there until they have all fitted for 90 frames. `lib/nescv`'s `NESCV_SPRITES` turns to a picture's names and its sprites in the same vertical blank, so they never show apart.
- The Intellivoice is MAME's SP0256 (`lib/sp0256`) in `src/intv.c`. It is on every game when `ivoice.bin` is on the card, as a real Intellivoice passes every cartridge through. Its samples are made as MAME makes them, up to the CPU's time at each access to $0080-$0081. While it talks, `src/intvcv.c` makes lists back to back with 100 samples each, with `lib/nescv`'s `NESCV_PCM` and `lib/arcade`'s DAC. Each sample is the voice mixed with the AY-3-8914's tones and noise, made as square waves at MAME's levels. The Intellivision then runs by the lists' time, so the voice keeps its pitch.

The formats, as their makers and users wrote them down:

- [The Intellicart's manual](http://www.macmess.org/downloads/IntellicartManual.pdf), by Chad Schell: the `.rom` file, its tables and the bank registers
- [The JLP programmer's guide](https://manuals.plus/m/fa81eae08be3973e079ad17394c6803c3f14bd660f93dbd70851a902305bf131.pdf), by Left Turn Only: page flipping, `PAGE` in a `.cfg`, and JLP's RAM, arithmetic and flash
- [The Intellivision wiki's Intellicart page](https://wiki.intellivision.us/index.php/Intellicart): the `.cfg` file's sections

## Tests

None of these have the BIOS or a game in the repository. They take them from folders of yours.

- `test/run.sh` runs the plugin on the kit's models of the console and the card, with no BIOS (it says what it needs) and, with `INTV_BIOS` and `INTV_GAME` set, with a game. `INTV_ECS_GAME` and `INTV_VOICE_GAME` add an ECS game and a game that talks, and `INTV_BIOS` alone adds ECS BASIC.
- `test/intv/compare.sh` runs a game on the Intellivision in `src/` and on MAME's `intv` (or `intvecs` or `intvoice`, with `SYSTEM=`), with the same made-up player, and compares the CPU, the RAM, the STIC and the picture every frame. With the Intellivoice it compares its samples too, one by one (`test/intv/speech.py`).
- `test/intv/plugin-compare.sh` does the same with the whole plugin on the console's models, the controllers going through the plugin's mapping. `SPEC=` types on the ECS's keyboard through the USB keyboard (`test/intv/mktype.py`).
- `test/intv/big.sh` makes test carts for large games (`test/intv/mkbig.py`, with its own small assembler), from 8K to 1.5 MB, and runs each on the Intellivision in `src/` and in the whole plugin. Each cart checks its own banks, pages, RAM and saves and says ALL OK or FAILED. `test/run.sh intv-big` runs it too, with `INTV_BIOS` set.
- `test/bench.c` counts the plugin's time on the cart's ARM with `tools/armcount`.

The scripts' first lines say what they need.
