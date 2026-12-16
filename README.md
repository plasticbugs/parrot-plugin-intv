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

## The card

- Games go in `/Intellivision`, as `.int`, `.bin` or `.rom` files, or zipped.
- `/BIOS/exec.bin` (8K) and `/BIOS/grom.bin` (2K) are the Intellivision's EXEC and GROM. Every game needs them.
- `/BIOS/ECS.bin` (24K) is the ECS's ROM, for the games that need the ECS, such as World Series Major League Baseball.
- MAME's file names work in `/BIOS` too: `ro-3-9503-003.u21` for the GROM, and `ecs_rom.20`, `ecs_rom.70` and `ecs_rom.e0` for the ECS.

## What's different

- Games that talk play without the voice, as on an Intellivision with no Intellivoice.
- The Intellivision's 160 pixels across are 240 on the console, each pair of pixels as three. Where 8 pixels in a row have more than two colours, some take a colour next to them.
- Tan and grey are both the console's grey.
- With the ECS, its sound chip and the Intellivision's share the console's three tones and one noise, so the loudest play.
- The ECS's music keyboard isn't there.

## Credits

- The Intellivision, from MAME 0.288: the CP1610 by Frank Palazzolo, the console and its STIC by Nathan Woods and Frank Palazzolo, the ECS and controllers by Fabio Priuli, the AY-3-8914 by Couriersud. BSD 3-Clause: <https://github.com/mamedev/mame>
- The picture encoder, from the NES plugin, by the Parrot Cart contributors, LGPL 2.1: <https://github.com/plasticbugs/parrot-plugin-nes>
- The AY sound on the SN76489, from the MSX plugin, by the Parrot Cart contributors, MIT: <https://github.com/plasticbugs/parrot-plugin-msx>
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
- `src/intvcv.c` puts the STIC's picture on the console with `lib/nescv`, and the AY-3-8914 on the SN76489 with `lib/ay2sn`, the 8914's envelope field turned into an AY-3-8910's volume.

## Tests

None of these have the BIOS or a game in the repository. They take them from folders of yours.

- `test/run.sh` runs the plugin on the kit's models of the console and the card, with no BIOS (it says what it needs) and, with `INTV_BIOS` and `INTV_GAME` set, with a game.
- `test/intv/compare.sh` runs a game on the Intellivision in `src/` and on MAME's `intv` (or `intvecs`, with `SYSTEM=intvecs`), with the same made-up player, and compares the CPU, the RAM, the STIC and the picture every frame.
- `test/intv/plugin-compare.sh` does the same with the whole plugin on the console's models, the controllers going through the plugin's mapping.
- `test/bench.c` counts the plugin's time on the cart's ARM with `tools/armcount`.

The scripts' first lines say what they need.
