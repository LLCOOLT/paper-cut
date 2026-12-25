# Paper Mario 64 Pit (code)

The Paper Mario 64 Pit example (`examples/mods/lua-pm64-pit`) as a native mod on the stable mod API (API 3):

- `game->setPm64Enemies(host, "jon_", 100, 1)`: every fight in the Pit's rooms is Paper Mario 64's enemies, only.
- `game->mapPlace`: the pipe in Star Haven down to the Pit, placed by code when Mario enters `tik_hv`.
- the `formation` event: floor 45's fight is Dry Bones, Bony Beetle, Dry Bones (`game->pm64Kind` by name).
- `maps/jon_03.json` .. `jon_06.json`: the Pit's way out back to Star Haven (map edits need no code).

Build it with the SDK: `tools\mod_sdk\build.ps1 examples\mods\native-pm64-pit` (Windows), `build.sh` on macOS and
Linux. The zip lands in `build/`; put it in your mods folder.

It needs your own Paper Mario ROM linked (Settings, Games and mods, Your games). Without it the game says so and the
Pit's usual enemies fight. See docs/MOD_SDK.md.
