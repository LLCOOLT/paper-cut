-- Paper Mario 64 Pit: an example Lua mod (docs/LUA_MODDING.md, "Paper Mario 64
-- enemies") with map edits (maps/, docs/MAP_EDITOR.md). maps/tik_hv.json puts a
-- pipe in Star Haven down to the Pit's first floor; maps/jon_03..06.json send the
-- Pit's way out (the rest floors' pipe, floor 100's) back to Star Haven. This
-- script makes the Pit's fights Paper Mario 64 enemies, and only there.

local share = ttyd.option("share", 3) + 1 -- the choice 0..3: rules' 1..4 (a quarter .. all)
local only = ttyd.option("only", 1) ~= 0

-- The rules hold while they're set: set them in the Pit, take them back elsewhere.
local function scope(room)
  local pit = room ~= nil and room:sub(1, 4) == "jon_"
  rules.set("pm64_enemies", pit and share or nil)
  rules.set("pm64_only", (pit and only) and 1 or nil)
  return pit
end

scope(map.name())
ttyd.on("map_load", scope)

-- A Pit fight being set up (the room's enemies are set up as it loads, before
-- map_load comes: the rules are set here too). Entries may be Paper Mario 64
-- enemies by name; a kind the area has no fight with is left out. Floor 45's
-- fight is a Dry Bones pair, the Pit's own kinds otherwise (with "only", the
-- ones with no Paper Mario 64 cousin are swapped after this).
ttyd.on("formation", function(area, room, units)
  if not scope(room) then
    return
  end
  if flags.gsw(ttyd.const("GSW_JON_FLOOR")) + 1 == 45 then
    units = {"Dry Bones", "Dry Bones"}
  end
  local names = {}
  for i, k in ipairs(units) do
    names[i] = type(k) == "string" and k or pm64.cousin(k) or battle.kind_name(k)
  end
  print(room .. ": " .. table.concat(names, ", "))
  return units
end)

-- Without the ROM the game says so itself (and the Pit's usual enemies
-- fight); a line on the HUD keeps it in view while in the Pit.
ttyd.on("hud", function()
  if map.name():sub(1, 4) == "jon_" and not pm64.ready() then
    hud.text(16, 452, "Paper Mario 64 enemies: link your Paper Mario ROM", 14, 0xFFE070FF)
  end
end)
