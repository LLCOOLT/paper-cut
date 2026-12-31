// The built-in randomizer's settings (ttyd_rando.h) as the generator's options (rando_gen.h) and as an open-world
// file's stamp has them (port/open_world.h). Without the game or a device's own things: what a seed is made with.
#pragma once

#include "port/open_world.h"
#include "rando_gen.h"
#include "ttyd_rando.h"

namespace ttyd_rando {

// designs: the badge maker's slots the seed holds; apWorld: this version has the TTYD AP mod's open world
inline Options optionsFor(const PortRandoSettings& s, unsigned designs, bool apWorld) {
  Options o;
  o.seed = s.seed;
  o.pools = (s.badges ? kBadges : 0u) | (s.items ? kItems : 0u) |
            (s.starPieces ? kStarPieces : 0u) | (s.shineSprites ? kShineSprites : 0u) |
            (s.keyItems && apWorld ? kKeyItems : 0u);
  o.logic = s.openWorld                                  ? kPaperCut
            : s.keyItems && apWorld ? kOpenWorld
                                                         : kVanillaStory;
  // (a Shine Sprite hunt has no Crystal Stars' goal, and its file keeps none: one left over from before the hunt was
  // chosen, its row hidden now, made another check and spoiler log than the file's own places)
  o.goalStars = s.openWorld && s.shineGoal > 0 && s.shineGoal <= PORT_RANDO_SHINE_STEPS ? 0 : s.openGoal;
  o.goalShines = s.openWorld && s.shineGoal > 0 && s.shineGoal <= PORT_RANDO_SHINE_STEPS
                     ? s.shineGoal * PORT_RANDO_SHINES_PER_STEP
                     : 0;
  o.pcLogic = s.logic;
  if (o.pcLogic < 3) o.goalShines = 0; // (a hunt's places were made as for all the Crystal Stars: portOpenStampRead)
  o.logicLevel = s.logicLevel >= 0 && s.logicLevel <= 2 ? s.logicLevel : 0;
  o.tricks = unsigned(s.tricks) & 0xFFu;
  o.extra = (s.shops ? kExtraShops : 0u) | (s.troubles ? kExtraTroubles : 0u) |
            (s.mystery ? kExtraMystery : 0u) | (s.pm64 && !s.openWorld && !(unsigned(s.finds) & kFindPm64) ? kExtraPm64 : 0u) |
            (s.moves ? kExtraMoves : 0u);
  o.entrances = !s.openWorld ? 0u
                 : (s.gates ? kEntranceGates : 0u) | (s.rooms ? kEntranceRooms : 0u) |
                       (s.mixWays ? kEntranceMix : 0u) |
                       (s.transports ? kEntranceTransports : 0u);
  o.finds = unsigned(s.finds) & kFindAll;
  o.designs = designs;
  o.common = s.commonBlocks == 1 && o.logic == kVanillaStory;
  return o;
}

// the stamp's goal byte: the Crystal Stars, or PORT_OPEN_GOAL_SHINES and the Shine Sprite hunt's count
inline int stampGoal(const PortRandoSettings& s, const Options& o) {
  return s.shineGoal > 0 && s.shineGoal <= PORT_RANDO_SHINE_STEPS
             ? int(PORT_OPEN_GOAL_SHINES) | (s.shineGoal * PORT_RANDO_SHINES_PER_STEP)
             : o.goalStars;
}

} // namespace ttyd_rando
