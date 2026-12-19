The first release. Intellivision plays Intellivision games on the ColecoVision, with the console's controllers as the hand controllers.

- It needs the Intellivision's EXEC and GROM as `/BIOS/exec.bin` and `/BIOS/grom.bin`. No ROMs or games come with it.
- Put games in `/Intellivision` as .int, .bin or .rom files, or zipped, and open one from the menu.
- With the ECS's ROM as `/BIOS/ECS.bin`, the games that need the ECS play too. Open the ECS ROM file from `/Intellivision` to use ECS BASIC without a game. A USB keyboard is the ECS's keyboard.
- With the Intellivoice's ROM as `/BIOS/ivoice.bin`, B-17 Bomber, Space Spartans, Bomb Squad, TRON Solar Sailer and World Series Major League Baseball talk.
- MAME's file names work in `/BIOS` too, in capitals or lowercase.
- USB pads work as hand controllers, and a pad's left stick gives the disc all 16 directions.

Source: https://github.com/plasticbugs/parrot-plugin-intv/tree/v0.2.0
