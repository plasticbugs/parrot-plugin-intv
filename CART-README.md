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
