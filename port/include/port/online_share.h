#ifndef PORT_ONLINE_SHARE_H
#define PORT_ONLINE_SHARE_H
/* How each saved value is shared online when each plays in their own game (docs/ONLINE_SHARING.md, made from this
 * table by tools/port/online_share.py; statesync_own_pc.inc and share_cure_pc.c read it). A value with no row here
 * fails that tool's --check (local CI), so a new one can't be shared by accident.
 *
 * Playing together the host's world is everyone's and none of this applies.
 *
 * The rules, for the join (two files that went on apart are made one; both games must work out the same):
 *   HIGH   the higher byte                       NUM    a number of two bytes: the higher (first the low byte)
 *   NUMB   the same, first the high byte         BITS   the bits of both
 *   UNION  a flag: set if either has it          STORY  the whole group as the player further in that chapter has it
 *   SET    the whole group from one player: the one who has one, then the greater (chapter: 0 the Trouble Center's,
 *          1 the players' own Troubles)
 *   CLOCK  a play-time stamp (8 bytes, high first), on each file's own clock: that it was made crosses, never its bytes
 *   COUNT  worked out from the places or locks taken, never merged as a number
 *   TRACK  the randomizer's chapter stories: each chapter the further of the two (open_world_pc.c)
 *   AWAY   the partners a scene sent away: both players', but for those who are in the party
 *   OWN    each player's own, never crosses      FILE   what makes the file the kind it is: never crosses
 *   MARK   what this file alone was given or looked at for, once: never crosses, and isn't sent at all. (A FILE value is
 *          in the whole progress, for the other game to see what file it is; a game from before the value had its row
 *          took it for its own file, which then counted as given that too)
 *   FREE   nothing is kept there
 * Live, a change goes to the others as it was made (words and flags as they now are, items and counts as +1 or -1),
 * but for OWN, FILE, MARK and FREE; COUNT is worked out again by each game, TRACK only ever goes up.
 *
 * X(first, last, chapter, rule, what): inclusive, sorted. chapter: whose story decides a STORY group (0: the game's
 * own). Neighbouring rows of one chapter with STORY are one group. */

#include "port/save_words.h"

enum {
    SHARE_HIGH, SHARE_NUM, SHARE_NUMB, SHARE_BITS, SHARE_UNION, SHARE_STORY, SHARE_SET, SHARE_CLOCK, SHARE_COUNT,
    SHARE_TRACK, SHARE_AWAY, SHARE_OWN, SHARE_FILE, SHARE_MARK, SHARE_FREE
};

/* a port feature's words by their name in save_words.h */
#define SHARE_GSW_OF(name) PORT_GSW_##name##_FIRST, PORT_GSW_##name##_LAST
#define SHARE_GSWF_OF(name) PORT_GSWF_##name##_FIRST, PORT_GSWF_##name##_LAST

#define PORT_SHARE_GSW(X)                                                                                              \
    X(1, 1, 0, HIGH, "nights at an inn")                                                                               \
    X(2, 3, 0, NUM, "the coins the thief took")                                                                        \
    X(4, 4, 0, HIGH, "how the save was made")                                                                          \
    X(5, 12, 0, CLOCK, "when the magazine told of Pungent's double points")                                            \
    X(13, 13, 0, FREE, "")                                                                                             \
    X(14, 21, 0, CLOCK, "when the magazine told of the Twilight Shop's double points")                                 \
    X(22, 22, 0, FREE, "")                                                                                             \
    X(23, 30, 0, CLOCK, "when the magazine told of the Excess Express stall's double points")                          \
    X(31, 31, 0, FREE, "")                                                                                             \
    X(32, 32, 0, HIGH, "the Power Bounce record, its low byte (with 35: portShareJoinWords)")                          \
    X(33, 34, 0, HIGH, "the Pit's deepest floor, its sign's Star Pieces")                                              \
    X(35, 35, 0, HIGH, "the Power Bounce record, its high byte (with 32)")                                             \
    X(36, 99, 0, FREE, "")                                                                                             \
    X(100, 107, 0, CLOCK, "when Frankly began his chapter 6 reading")                                                  \
    X(108, 115, 0, CLOCK, "when the contact lens was ordered")                                                         \
    X(116, 117, 0, HIGH, "Lumpy's investments, the parlor's secrets told")                                             \
    X(118, 125, 0, HIGH, "the badge shop's bargains")                                                                  \
    X(126, 149, 0, FREE, "")                                                                                           \
    X(SHARE_GSW_OF(AP_GIVEN), 0, MARK, "Archipelago: the slot's own items the game gave")                              \
    X(289, 300, 0, FREE, "")                                                                                           \
    X(301, 301, 0, HIGH, "the can in hei_13, this visit")                                                              \
    X(302, 309, 0, FREE, "")                                                                                           \
    X(SHARE_GSW_OF(AP_COPIED), 0, MARK, "Archipelago: the slot's own items the server gave first")                     \
    X(449, 500, 0, FREE, "")                                                                                           \
    X(501, 507, 3, STORY, "the Glitz Pit's match: opponent, rule, rank before it")                                     \
    X(508, 515, 0, CLOCK, "when Mario got Yoshi's egg")                                                                \
    X(516, 518, 0, FREE, "")                                                                                           \
    X(519, 564, 3, STORY, "the Glitz Pit's points, two bytes a fighter")                                               \
    X(565, 579, 0, FREE, "")                                                                                           \
    X(580, 580, 3, STORY, "Mario's rank in the Glitz Pit (lower is better)")                                           \
    X(581, 650, 0, FREE, "")                                                                                           \
    X(651, 668, 2, STORY, "the Great Tree's Punies: following, caught, where, their count")                            \
    X(669, 720, 0, FREE, "")                                                                                           \
    X(721, 721, 0, HIGH, "Whacka's bumps")                                                                             \
    X(722, 820, 0, FREE, "")                                                                                           \
    X(821, 823, 6, STORY, "the Excess Express's passengers")                                                           \
    X(824, 869, 0, FREE, "")                                                                                           \
    X(870, 870, 6, STORY, "the train's leg")                                                                           \
    X(871, 1070, 0, FREE, "")                                                                                          \
    X(1071, 1071, 0, HIGH, "tries at the fortress's locked door")                                                      \
    X(1072, 1120, 0, FREE, "")                                                                                         \
    X(1121, 1121, 8, STORY, "right doors in a row in the endless corridor")                                            \
    X(1122, 1122, 8, COUNT, "keys in the Riddle Tower's stands: the eight flags from 4331")                            \
    X(1123, 1124, 8, STORY, "las_17's order, the Shadow Queen's HP")                                                   \
    X(1125, 1220, 0, FREE, "")                                                                                         \
    X(1221, 1223, 0, HIGH, "Bowser's stages: lives, time, power")                                                      \
    X(1224, 1320, 0, FREE, "")                                                                                         \
    X(1321, 1321, 0, OWN, "the Pit's floor now")                                                                       \
    X(1322, 1419, 0, FREE, "")                                                                                         \
    X(1420, 1420, 0, SET, "the Trouble taken (with its bytes 1469 and its flags 5405)")                                \
    X(1421, 1428, 0, CLOCK, "when Trouble 7 was done")                                                                 \
    X(1429, 1436, 0, CLOCK, "when Trouble 12 was done")                                                                \
    X(1437, 1444, 0, CLOCK, "when Trouble 13 was done")                                                                \
    X(1445, 1452, 0, CLOCK, "when Trouble 15 was done")                                                                \
    X(1453, 1460, 0, CLOCK, "when Trouble 20 was done")                                                                \
    X(1461, 1468, 0, CLOCK, "when Trouble 26 was done")                                                                \
    X(1469, 1474, 0, SET, "the Trouble taken, its bytes")                                                              \
    X(1475, 1475, 0, FREE, "")                                                                                         \
    X(SHARE_GSW_OF(PLAYER_TROUBLE), 1, SET, "a player's Trouble taken, its progress, those paid for")                  \
    X(1550, 1565, 0, NUM, "Wrapped: Game Overs, partners' battles")                                                    \
    X(1566, PORT_GSW_WRAPPED_LAST, 0, HIGH, "Wrapped: bosses' tries, badges worn")                                     \
    X(SHARE_GSW_OF(TROUBLES_MORE), 0, SET, "the Troubles held (with their flags)")                                     \
    X(SHARE_GSW_OF(LUIGI_CHALLENGE), 0, FILE, "Luigi's challenge")                                                     \
    X(1695, 1695, 0, FREE, "")                                                                                         \
    X(SHARE_GSW_OF(AP_DIRTY), 0, FILE, "Archipelago")                                                                  \
    X(SHARE_GSW_OF(FILE_PAY), 0, MARK, "what the file was paid by its device's records: their marks")                  \
    X(SHARE_GSW_OF(AP_LOCATIONS), 0, FILE, "Archipelago: places checked")                                              \
    X(1790, 1791, 0, FREE, "")                                                                                         \
    X(SHARE_GSW_OF(AP_RECEIVED), 0, FILE, "Archipelago: items received")                                               \
    X(1796, 1800, 0, FREE, "")                                                                                         \
    X(SHARE_GSW_OF(AP_COUNTERS), 0, FILE, "Archipelago: items received, counted")                                      \
    X(SHARE_GSW_OF(LOOK_HP), 0, OWN, "each partner's own HP")                                                          \
    X(SHARE_GSW_OF(LOOK_HP_POUCH), 0, OWN, "each partner's own HP: whose the pouch holds")                             \
    X(1841, 1842, 0, NUM, "the week the Parlor league paid")                                                           \
    X(1843, 1844, 0, NUM, "the day of Zess T.'s order")                                                                \
    X(1845, 1849, 0, HIGH, "orders brought, the photo job taken")                                                      \
    X(SHARE_GSW_OF(RUN_RULES), 0, OWN, "run rules: partners gone, benched, the one partner")                           \
    X(SHARE_GSW_OF(PIT_KEPT), 0, HIGH, "the Pit's rest floor kept")                                                    \
    X(SHARE_GSW_OF(BADGE_BUILDER), 0, OWN, "combined badges")                                                          \
    X(SHARE_GSW_OF(LOOK_HP_MAX), 0, OWN, "each partner's own HP: the most")                                            \
    X(SHARE_GSW_OF(PCAP_SLOT), 0, FILE, "Paper Cut's Archipelago world: the slot")                                     \
    X(PORT_GSW_OPEN_FIRST, PORT_GSW_OPEN_FIRST + 57, 0, FILE, "the randomizer's stamp: seed, pools, goal")             \
    X(PORT_GSW_OPEN_FIRST + 58, PORT_GSW_OPEN_FIRST + 73, 0, TRACK, "the randomizer's story of chapters 1 to 8")       \
    X(PORT_GSW_OPEN_FIRST + 74, PORT_GSW_OPEN_FIRST + 75, 0, FILE, "the randomizer's stamp")                           \
    X(PORT_GSW_OPEN_FIRST + 76, PORT_GSW_OPEN_FIRST + 76, 0, AWAY, "the randomizer's partners a scene sent away")      \
    X(PORT_GSW_OPEN_FIRST + 77, PORT_GSW_OPEN_LAST, 0, FILE, "the randomizer's notices, order, logic, rules")          \
    X(2011, 2011, 0, BITS, "PM64 partners told")                                                                       \
    X(2012, 2018, 0, OWN, "the partners worn")                                                                         \
    X(2019, 2019, 0, BITS, "Bow told, Watt's stand-in")                                                                \
    X(SHARE_GSW_OF(MEMBERS), 0, HIGH, "the members' layout")                                                           \
    X(SHARE_GSW_OF(PCAP_RECEIVED), 0, FILE, "Paper Cut's Archipelago world: items received")                           \
    X(SHARE_GSW_OF(ALONE), 0, OWN, "Mario alone")                                                                      \
    X(SHARE_GSW_OF(PM64_BOSSES), 0, BITS, "PM64 bosses beaten")                                                        \
    X(SHARE_GSW_OF(PM64_HAVEN), 0, BITS, "Star Haven seen")                                                            \
    X(SHARE_GSW_OF(PM64_GIFT), 0, BITS, "Rowf's badges given")                                                         \
    X(SHARE_GSW_OF(KEELHAUL), 0, HIGH, "Keelhaul Key's jump stands")                                                   \
    X(SHARE_GSW_OF(TWILIGHT_PIPE), 0, HIGH, "Twilight Town's pipe")                                                    \
    X(SHARE_GSW_OF(PALACE_PIPE), 0, HIGH, "the Palace gate's pipe")                                                    \
    X(SHARE_GSW_OF(LOAD_MODES), 0, OWN, "Mario's state in a snapshot")                                                 \
    X(2034, 2035, 0, NUM, "the week of the treasure map seen")                                                         \
    X(2036, 2037, 0, NUM, "the week of the treasure dug up")                                                           \
    X(2038, 2039, 0, HIGH, "the wanted poster taken, Prince Mush's bouts")                                             \
    X(SHARE_GSW_OF(HARDCORE), 0, FILE, "the hardcore mark")                                                            \
    X(SHARE_GSW_OF(PM64_DOJO), 0, BITS, "the dojo's wins")                                                             \
    X(SHARE_GSW_OF(LUIGI_PARTNERS), 0, BITS, "retired")                                                                \
    X(SHARE_GSW_OF(SPM_BOSSES), 0, BITS, "SPM bosses' first wins")                                                     \
    X(SHARE_GSW_OF(SS_BOSSES), 0, BITS, "Sticker Star bosses' first wins")                                             \
    X(SHARE_GSW_OF(EXPRESS_MYSTERY), 6, STORY, "the train's mystery now")

/* The flags: UNION all, places taken among them, but for these. Every flag a script or C function of the game clears
 * again has a row (--check): set in one file and rightly cleared in the other, "either has it" would bring it back. */
#define PORT_SHARE_GSWF(X)                                                                                             \
    X(1, 1, 0, UNION, "the shop's prize: given at the next talk")                                                      \
    X(6, 6, 0, UNION, "Merluvlee: put back on each visit")                                                             \
    X(39, 39, 5, STORY, "the ship under way")                                                                          \
    X(237, 237, 0, UNION, "Merluvlee greeted: put back on each visit")                                                 \
    X(257, 257, 0, UNION, "the lottery's cheat talk: put back in it")                                                  \
    X(1176, 1176, 0, STORY, "Frankie and Francesca helped")                                                            \
    X(1178, 1178, 5, STORY, "the ship's arrival to come")                                                              \
    X(1180, 1180, 5, STORY, "the ship at the dock to come")                                                            \
    X(1203, 1203, 0, UNION, "Merlon's portent: its scene clears it")                                                   \
    X(1206, 1206, 0, UNION, "Charlieton: put back on each visit")                                                      \
    X(1220, 1220, 6, STORY, "Frankly's reading under way")                                                             \
    X(1223, 1223, 0, UNION, "the drop under Rogueport: put back on landing")                                           \
    X(1227, 1227, 0, UNION, "the parlor card shown: put back on each visit")                                           \
    X(1229, 1229, 0, UNION, "a parlor game left: put back in gor_03")                                                  \
    X(1250, 1250, 0, UNION, "Merlon greeted: put back on each visit")                                                  \
    X(1326, 1326, 7, STORY, "the teleporter's ride to the fortress")                                                   \
    X(1334, 1334, 0, UNION, "the Punies' secret door: its switch turns it either way")                                 \
    X(1371, 1371, 0, UNION, "Chet Rippo greeted: put back on each visit")                                              \
    X(1476, 1476, 1, STORY, "pushed out of the Red Bones' room")                                                       \
    X(1482, 1482, 0, UNION, "gon_04's stairs: the switch turns them either way")                                       \
    X(1774, 1775, 0, UNION, "the castle's stones taken: put back in hei_00 (open world)")                              \
    X(1803, 1803, 0, UNION, "Koops's lesson: his scene clears it")                                                     \
    X(2079, 2079, 4, STORY, "dropped into the Steeple")                                                                \
    X(2081, 2081, 4, STORY, "Mario is a shadow (chapter 4)")                                                           \
    X(2227, 2227, 4, STORY, "carried out by the Boos")                                                                 \
    X(2374, 2385, 3, STORY, "the Glitz Pit's escorts and ways in to come")                                             \
    X(2388, 2389, 3, STORY, "a match kept, its result to come")                                                        \
    X(2392, 2393, 3, STORY, "the scene after the first match, the promotion to come")                                  \
    X(2399, 2400, 3, STORY, "the title match's scenes")                                                                \
    X(2403, 2403, 3, STORY, "the lobby's crowd for the champion")                                                      \
    X(2440, 2440, 0, UNION, "the yellow block: put back when broken before its step")                                  \
    X(2442, 2443, 3, STORY, "the last match won, its rule kept")                                                       \
    X(2447, 2447, 3, STORY, "the cake")                                                                                \
    X(2449, 2449, 3, STORY, "the poisoned cake on the table")                                                          \
    X(2452, 2454, 3, STORY, "the scenes left out")                                                                     \
    X(2465, 2487, 3, STORY, "the fighters ranked below Mario")                                                         \
    X(2505, 2505, 3, STORY, "the major league left")                                                                   \
    X(2526, 2526, 3, STORY, "a door moving")                                                                           \
    X(2529, 2529, 3, STORY, "the ranking kept")                                                                        \
    X(2532, 2532, 3, STORY, "the last opponent known")                                                                 \
    X(2827, 2827, 2, STORY, "Petuni's egg given: put back outside the tree")                                           \
    X(2830, 2830, 2, STORY, "an orb on its pedestal")                                                                  \
    X(2836, 2836, 2, STORY, "Punio waiting at the cell")                                                               \
    X(2840, 2843, 2, STORY, "the Jabbi's mushroom, mri_05's door and orbs")                                            \
    X(2848, 2848, 2, STORY, "a fight lost to the Jabbies")                                                             \
    X(2856, 2856, 2, STORY, "the second fight lost to the Jabbies")                                                    \
    X(2859, 2859, 2, STORY, "an orb on its pedestal")                                                                  \
    X(2861, 2861, 2, STORY, "an orb on its pedestal")                                                                  \
    X(2863, 2865, 2, STORY, "an orb, the bomb's scene to come, mri_15's door")                                         \
    X(2870, 2870, 2, STORY, "an orb on its pedestal")                                                                  \
    X(2880, 2880, 2, STORY, "the bomb's countdown to come")                                                            \
    X(3125, 3125, 5, STORY, "the ship leaving for Keelhaul Key")                                                       \
    X(3152, 3152, 0, UNION, "the mango: grows again")                                                                  \
    X(3444, 3449, 6, STORY, "the train: a scene's entry, cabins, the ghost")                                           \
    X(3453, 3456, 6, STORY, "the train's later rides")                                                                 \
    X(3459, 3461, 6, STORY, "the train: a cabin, where it arrived")                                                    \
    X(3576, 3576, 6, STORY, "the bridge's scene to come")                                                              \
    X(3578, 3583, 6, STORY, "the train: its way back, where it stands")                                                \
    X(4175, 4175, 7, STORY, "the teleporter's arrival")                                                                \
    X(4188, 4190, 7, STORY, "the crane's buttons")                                                                     \
    X(4204, 4205, 7, STORY, "Peach in disguise")                                                                       \
    X(4217, 4217, 7, STORY, "the pixel Mario")                                                                         \
    X(4325, 4325, 8, STORY, "a wrong door taken")                                                                      \
    X(4353, 4354, 8, STORY, "las_19's two switches")                                                                   \
    X(5405, 5421, 0, SET, "the Trouble taken, its flags (with 1420)")                                                  \
    X(5667, 5699, 0, FILE, "Chapter select: the chapter this save is in again; its kept story is that computer's")     \
    X(SHARE_GSWF_OF(TROUBLES_MORE), 0, SET, "the Troubles held, their flags (with their bytes)")                       \
    X(SHARE_GSWF_OF(CLUE_NOTEBOOK), 0, UNION, "clues read")                                                            \
    X(SHARE_GSWF_OF(AP_SLOT), 0, FILE, "Archipelago: the slot this file plays")                                        \
    X(SHARE_GSWF_OF(AP_LOCATIONS), 0, FILE, "Archipelago: places checked")                                             \
    X(SHARE_GSWF_OF(RANDO_DAZZLE), 0, FILE, "randomizer: Dazzle's rewards taken (with 1726)")                             \
    X(SHARE_GSWF_OF(AP_PLACES), 0, MARK, "Archipelago: places on a shared counter, found")                             \
    X(SHARE_GSWF_OF(GLITZ_RULES), 3, STORY, "Remake rules: the Glitz Pit's last ten conditions")                       \
    X(6540, 6577, 0, FILE, "shared storage: this save's box and revision, that computer's")                            \
    X(6578, 6578, 6, STORY, "open world: the train's first ride passed by, its places still to come")                  \
    X(6579, 6585, 0, UNION, "open world: a place of that ride given later; its item goes along as any")                \
    X(SHARE_GSWF_OF(RAID_WEEK), 0, MARK, "the raid's week whose Star Piece the file was given")                        \
    X(SHARE_GSWF_OF(AP_EVER), 0, FILE, "Archipelago: items ever received")                                             \
    X(SHARE_GSWF_OF(PCAP), 0, UNION, "a seed's PM64 partners: found")                                                  \
    X(SHARE_GSWF_OF(B2_ADVENTURE), 0, UNION, "wanted posters, Prince Mush")                                            \
    X(SHARE_GSWF_OF(MEMBER_JOINED), 0, UNION, "members joined")                                                        \
    X(SHARE_GSWF_OF(PIXL_JOIN_SEEN), 0, UNION, "the Pixls looked at once")                                             \
    X(SHARE_GSWF_OF(MEMBER_RANK), 0, UNION, "members' ranks")                                                          \
    X(SHARE_GSWF_OF(SUPER_BLOCKS), 0, UNION, "Super Blocks used")                                                      \
    X(SHARE_GSWF_OF(ULTRA_STONE), 0, UNION, "the Ultra Stone found")                                                   \
    X(SHARE_GSWF_OF(RANK_MEND), 0, MARK, "ranks lost given back, once a file")                                         \
    X(7178, 7178, 0, UNION, "remake maps: the pipe room's pipe to Rogueport open")                                     \
    X(7179, 7179, 0, FILE, "remake maps: a file from before that pipe's switch looked at, once a file")                \
    X(SHARE_GSWF_OF(PALACE_HALL), 0, UNION, "remake maps: the Palace's last hall reached, its pipe's scene seen")      \
    X(SHARE_GSWF_OF(STEEPLE_PIPE), 0, UNION, "remake maps: the Creepy Steeple's pipe back open")                       \
    X(SHARE_GSWF_OF(AMBUSHES), 0, UNION, "remake maps: ambushes over")                                                 \
    X(SHARE_GSWF_OF(KEELHAUL_STAND), 0, UNION, "remake maps: Keelhaul Key's jump stand open")                          \
    X(SHARE_GSWF_OF(RUN_STREAK), 0, OWN, "Remake rules: battles run from in a row")                                    \
    X(7188, 7188, 0, UNION, "Frankly's thesis badge given, with the badge")                                            \
    X(7189, 7191, 0, UNION, "open world: an item passed by, given back; it goes along as any item")                    \
    X(SHARE_GSWF_OF(MOVE_ITEMS), 0, UNION, "partner moves found")                                                      \
    X(7207, 7209, 0, UNION, "open world: an item passed by, given back; it goes along as any item")                    \
    X(SHARE_GSWF_OF(FLIP_SECRETS), 0, UNION, "flip secrets found")                                                     \
    X(SHARE_GSWF_OF(LUIGI_PARTNERS), 0, UNION, "Luigi's partners: joined, ranks")                                      \
    X(7271, 7288, 0, FILE, "a seed's finds: part of what makes the file its kind")                                     \
    X(7289, 7289, 0, FILE, "a seed's Kersti waits to be found: each game sets its own file up")                        \
    X(7290, 7290, 0, UNION, "a seed's Kersti found")                                                                   \
    X(7291, 7291, 0, FILE, "a seed's finds set up here: taken over, this file's own partners stayed locked")           \
    X(7292, 7292, 0, UNION, "open world: the Pirate's Grotto's floodgate up")                                          \
    X(7293, 7293, 0, OWN, "open world: the way back told to this player")                                              \
    X(SHARE_GSWF_OF(SIDE_JOBS), 0, UNION, "parlor medals, photo jobs")                                                 \
    X(SHARE_GSWF_OF(WHO_NAMES_MORE), 0, UNION, "names heard")                                                          \
    X(SHARE_GSWF_OF(PLACE_BANNERS), 0, UNION, "place banners shown")                                                   \
    X(7416, 7432, 0, FILE, "the classic randomizer's run this file was begun in")                                      \
    X(7433, 7438, 0, UNION, "a seed's Luigi partners found")                                                           \
    X(SHARE_GSWF_OF(FIELD_TRIALS), 0, UNION, "field trials' medals")                                                   \
    X(SHARE_GSWF_OF(LOOK_HP_LUIGI), 0, OWN, "Luigi's partners' own HP")                                                \
    X(SHARE_GSWF_OF(PIXL_GATES), 0, UNION, "the Pixls' gates")                                                         \
    X(SHARE_GSWF_OF(WHO_NAMES), 0, UNION, "names heard")                                                               \
    X(SHARE_GSWF_OF(POSTGAME), 0, UNION, "postgame extras")                                                            \
    X(SHARE_GSWF_OF(PLAYBILL_GIFTS), 0, MARK, "the Playbill's gifts claimed")                                          \
    X(SHARE_GSWF_OF(PLAYER_TROUBLE), 1, SET, "a player's Trouble: its item picked up (with its bytes)")                \
    X(SHARE_GSWF_OF(LEGEND), 0, UNION, "Legend ranks")                                                                 \
    X(SHARE_GSWF_OF(EXPRESS_MYSTERY), 0, UNION, "the train's mysteries solved")                                        \
    X(SHARE_GSWF_OF(SPM_REMATCH), 0, UNION, "Mr. L's rematch won")                                                     \
    X(SHARE_GSWF_OF(SS_THINGS), 0, UNION, "Things bought")

/* the Riddle Tower's eight stands and the count of them (rels/las/src/las_10.c) */
#define SHARE_TOWER_FLAG 4331
#define SHARE_TOWER_FLAGS 8
#define SHARE_TOWER_COUNT 1122

#ifdef __cplusplus
extern "C" {
#endif

/* An item's places (port/archipelago/place_items.cpp): each saved flag that says a place was emptied, and the item it
 * holds in the file in play (its seed's, this run's randomizer's, else the game's). Their count; *key names the list:
 * two games may count by it only when theirs are the same. */
typedef struct PortPlaceItem {
    unsigned short flag;
    short item;
} PortPlaceItem;
int portPlaceItems(const PortPlaceItem** out, unsigned* key);

/* each field frame (gameplus_pc.c), online or not: the counts worked out again from what was taken, a play-time stamp
 * from another player's clock brought to this file's, the Riddle Tower's door when nobody was there to open it */
void portShareCureFrame(void);
/* words this game put right for this file alone: not sent as a change (statesync_own_pc.inc) */
void portStateSyncWordsHere(int first, int n);

#ifdef __cplusplus
}
#endif
#endif
