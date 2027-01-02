Changes since 0.2.2:

- Antarctic Tales (Enhanced Edition) plays now. It used to stop with "The game is too big".
- Larger games load too. Test programs up to 1.5 MB work.
- A `.bin` game with a `.cfg` file works. Keep the two together with the same name, or in one `.zip`.
- Games can switch ROM pages and banks, and use extra RAM on the cartridge.
- JLP games work: the extra RAM, the fast math, and saves. Saves go to a `.sav` file next to the game.
- If a game needs something the plugin doesn't have, such as its `.cfg` file, the screen says what.

Large games and JLP have only run in simulation, with our test programs. No real large game has been tried, and none of this has run on a console yet.

Source: https://github.com/plasticbugs/parrot-plugin-intv/tree/v0.3.0
