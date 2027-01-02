Changes since 0.2.3:

- Large games load now, up to 2 MB.
- A `.bin` game with a `.cfg` file works. Keep the two together with the same name, or in one `.zip`.
- Games can switch ROM pages and banks, and use extra RAM on the cartridge.
- JLP games work: the extra RAM, the fast math, and saves. Saves go to a `.sav` file next to the game.
- If a game needs something the plugin doesn't have, such as its `.cfg` file, the screen says what.

The large sizes and JLP have only run in simulation, with test programs up to 1.5 MB. No real large game has been tried yet.

Source: https://github.com/plasticbugs/parrot-plugin-intv/tree/v0.3.0
