# Would You Rather

Beat Geometry Dash with **Would You Rather**.

Every time you start a new level, you pick between two random options: a red card and a blue card. They might be **curses** (Game Speed x1.1, Gamemode Randomizer...), **blessings** (Shield, Cleanse, Reroll) or pure **chaos** (RGB Mode, Random Icon...). Whatever you pick stays for the rest of the run, so it all stacks up.

- Once picked, an option can't be picked again. Options you passed on can come back.
- **Run Log** in the pause menu shows everything you've picked, and lets you reset the run.
- **Freestyle** (mod settings) is safe mode: play the chaos on any level, nothing gets saved.

## Building
Targets **Geode 6.1.0 / GD 2.2091**. Standard Geode mod: `geode build`, or CMake with `GEODE_SDK` set.

If CMake fails with "fmt-module has C++ sources that may use modules" (seen with clang-cl), configure with `-DFMT_MODULE=OFF`.
