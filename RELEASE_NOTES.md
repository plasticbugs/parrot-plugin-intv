Changes since 0.2.3:

- Large games load now. A `.rom` can be as big as the format allows, and a `.bin` up to 2 MB.
- A `.bin` game with a `.cfg` file works. Keep the two together with the same name, or in one `.zip`.
- Games can switch ROM pages and banks, and use extra RAM on the cartridge, 8 or 16 bits wide.
- JLP's extra RAM and fast math work. Games that save to JLP flash can save while you play, but the saves are gone when you leave the game.
- If a game needs something the plugin doesn't have, such as its `.cfg` file, the screen says what.

All of this was checked with test programs, not with real large games yet.

Source: https://github.com/plasticbugs/parrot-plugin-intv/tree/v0.3.0
