# Paper Mario 64 Pit (Lua)

An example mod: a pipe in Star Haven down to the Pit of 100 Trials, where every fight is Paper Mario 64's enemies.

- `maps/tik_hv.json`: the pipe in Star Haven (down to `jon_00`, entrance `dokan_2`, the floor word set to floor 1)
  and a sign. Made in the map editor, then edited by hand.
- `maps/jon_03.json` .. `jon_06.json`: the Pit's way out (the rest floors' pipe and floor 100's, `dokan_1`) back
  to Star Haven.
- `lua/main.lua`: the rules `pm64_enemies` and `pm64_only`, set in the Pit's rooms only; floor 45 a Dry Bones pair
  by name.

It needs your own Paper Mario ROM linked (Settings, Games and mods, Your games). Without it the game says so and the
Pit's usual enemies fight. Online, every player needs the mod and a linked ROM.

Copy the folder into your mods folder. See docs/LUA_MODDING.md ("Paper Mario 64 enemies") and docs/MAP_EDITOR.md.
