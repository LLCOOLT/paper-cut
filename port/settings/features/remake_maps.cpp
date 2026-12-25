// The remake's map changes (port/include/port/remake_maps.h, docs/REMAKE_MAPS.md):
// a switch each, off by default, on the settings page's Enhancements tab.
#include "port/remake_maps.h"
#include "port/settings.h"

namespace {

constexpr const char* kTab = "Enhancements";
constexpr unsigned kPlay = PORT_SETTING_CHANGES_PLAY;
// (1 is what On was before 0.7.1: a settings file from then keeps every block and ambush it had)
constexpr const char* kMore[] = {"Off", "The remake's and more", "The remake's"};

const bool sAdded = [] {
  portRemakeMap(0); // declares the settings
  portSettingsAddToggle(kTab, "Warp pipes in the sewers",
                        "The Director's Cut sewer pipe rooms open from the room before the Pit of 100 Trials, and "
                        "their last pipe asks where to: Rogueport's plaza, and each chapter's town once its Crystal "
                        "Star is in. Travel to stays as it is.",
                        kPlay, portRemakeMapKey(PORT_RM_WARP_PIPES),
                        "remake warp pipe sewers hub travel crystal star rogueport");
  portSettingsAddToggle(kTab, "The remake's pipe room",
                        "The sewers' two warp pipe rooms as in the remake: a numbered pipe to each chapter's town "
                        "and one back there, open once that chapter is over, and a pipe to Rogueport by a blue "
                        "switch.",
                        kPlay, portRemakeMapKey(PORT_RM_PIPE_ROOM),
                        "remake pipe room warp sewers rogueport glitzville twilight town fahr outpost crystal star");
  portSettingsAddToggle(kTab, "The remake's shortcut pipes",
                        "The remake's: a pipe in the Creepy Steeple's basement to Twilight Town, and one back once "
                        "Mario has used it and is himself again; and a pipe between the Palace of Shadow's gate and "
                        "the hall before the last battles, once Mario has reached it. Paper Cut's own: from where "
                        "Last Stand P was in Hooktail Castle down to the gate, and from the Palace's last hall back "
                        "to its gate. In the remake's rooms, after chapter 1, Hooktail Castle has the remake's two "
                        "side pipes instead.",
                        kPlay, portRemakeMapKey(PORT_RM_SHORTCUT_PIPES),
                        "remake shortcut pipe hooktail castle creepy steeple twilight town palace of shadow");
  portSettingsAddToggle(kTab, "Excess Express skips Riverside",
                        "After chapter 6, going to sleep on the train asks whether to stop at Riverside Station or "
                        "ride straight through to Poshley Heights or Rogueport.",
                        kPlay, portRemakeMapKey(PORT_RM_EXPRESS),
                        "remake excess express train riverside station skip poshley heights");
  portSettingsAddToggle(kTab, "Chapter shortcuts",
                        "Pipes for the long walks back and forth: Twilight Town and the Creepy Steeple both ways "
                        "once the Steeple has been reached, and the Palace of Shadow's riddle tower back to its "
                        "gate.",
                        kPlay, portRemakeMapKey(PORT_RM_CHAPTER_SHORTCUTS),
                        "remake chapter shortcut pipe backtracking twilight trail keelhaul key fortress palace");
  portSettingsAddToggle(kTab, "Keelhaul Key and the Grotto",
                        "The remake's: a switch on the jungle's west ledge that drops a jump stand below it, the "
                        "Pirate's Grotto's floating barrels back after chapter 5, and the jungle's Fuzzies stay. "
                        "Paper Cut's own: jump stands between the castaways' camp and Skull Rock once Bobbery has "
                        "joined; after chapter 5, Sushie can swim from the Grotto's hidden dock out to the beach. The"
                        " barrels, the Fuzzies and that way out from the next room.",
                        kPlay, portRemakeMapKey(PORT_RM_KEELHAUL),
                        "remake keelhaul key pirate's grotto barrels jump stand fuzzies sushie swim cortez ship dock beach");
  portSettingsAddToggle(kTab, "Jump down the Steeple's stairs",
                        "The stairs in the Creepy Steeple's stair room lose their side fences, so Mario can jump "
                        "down from them.", kPlay,
                        portRemakeMapKey(PORT_RM_STEEPLE_STAIRS), "remake creepy steeple stairs jump down");
  portSettingsAddToggle(kTab, "A shorter hunt for General White",
                        "In chapter 7, Petalburg's hint is enough for Twilight Town's: Glitzville and Boggly Woods "
                        "are skipped on the way back to Fahr Outpost.",
                        kPlay, portRemakeMapKey(PORT_RM_TWILIGHT),
                        "remake general white hunt twilight town petalburg fahr outpost chapter 7");
  portSettingsAddChoice(kTab, "New Save and Heart Blocks",
                        "The remake's: the Save Blocks and Heart Blocks it added and what they ask, read from your "
                        "linked remake. The remake's and more: Paper Cut's own as well, in the Creepy Steeple, on the "
                        "Excess Express and in other places. With no remake linked, Paper Cut's own only.",
                        kPlay, portRemakeMapKey(PORT_RM_BLOCKS), kMore, 3,
                        "remake save block heart block recovery new");
  portSettingsAddChoice(kTab, "New ambush battles",
                        "The remake's: a Koopa Troopa leaps out of a bush in Petal Meadows, and a Bulky Bob-omb "
                        "falls in the Pirate's Grotto on the way back from its black chest, once each. The remake's "
                        "and more: Paper Cut's own as well, on the path to Shhwonk Fortress, in the Grotto's water "
                        "room and an Elite X-Naut in the X-Naut Fortress. From the next room.",
                        kPlay, portRemakeMapKey(PORT_RM_AMBUSHES), kMore, 3,
                        "remake ambush battle shhwonk fortress pirate's grotto elite x-naut");
  portSettingsAddToggle(kTab, "Charlieton and a Grotto salesman",
                        "Charlieton sells in Boggly Woods by the Great Tree's pipe, and a Toad salesman waits at "
                        "the end of the Pirate's Grotto.",
                        kPlay, portRemakeMapKey(PORT_RM_MERCHANTS),
                        "remake charlieton shop boggly woods toad salesman pirate's grotto");
  return true;
}();

} // namespace
