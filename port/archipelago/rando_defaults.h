// The built-in randomizer's settings before a player chose any (ttyd_rando.h's PortRandoSettings). By name: filled by
// position, a field added in the middle of the struct moved every value behind it one along, unseen (0.7.1's test
// builds: the logic's version landed in the badge designs, and new open worlds got the oldest logic). Every place that
// needs a full set starts from this.
#pragma once

#include "rando_gen.h"
#include "ttyd_rando.h"

namespace ttyd_rando {

constexpr PortRandoSettings defaultSettings() {
  PortRandoSettings s{}; // (whatever isn't named is off)
  s.badges = 1;
  s.items = 1;
  s.starPieces = 1;
  s.shineSprites = 1;
  s.spoiler = 1;
  s.logic = Options::kPcLogicVersion;
  s.commonBlocks = 1; // (a seed from before them never gets them: ttyd_rando.cpp's parseSettings, rando_link.h)
  return s;
}

static_assert(defaultSettings().logic == Options::kPcLogicVersion && defaultSettings().designs == 0 &&
                  defaultSettings().finds == 0 && defaultSettings().enabled == 0 && defaultSettings().openWorld == 0,
              "a new game gets the newest logic, and nothing of a later version is on by itself but the common blocks");

// A "logic" kept in the player's settings, as it is to be played. 0 is a test build's of 0.7.1, which wrote it for
// every new seed: the newest, as that seed was meant (the files begun there keep their own); so is any number this
// version doesn't know. run: a session's or a replay's settings, played as they were made: 0 stays.
constexpr int settingsLogic(double n, bool run) {
  return n >= (run ? 0 : 1) && n <= Options::kPcLogicVersion ? int(n) : Options::kPcLogicVersion;
}

// The seed is a new one, or typed by hand: the newest logic, and the common blocks unless the player turned them off
inline void seedIsNew(PortRandoSettings& s) {
  s.logic = Options::kPcLogicVersion;
  if (s.commonBlocks == PORT_RANDO_COMMON_OLD) s.commonBlocks = 1;
}

} // namespace ttyd_rando
