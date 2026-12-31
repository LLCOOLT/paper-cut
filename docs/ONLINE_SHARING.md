# What two files share online

Made by `tools/port/online_share.py` from `port/include/port/online_share.h`; don't edit it here.

**Playing together** there is one file, the host's: every value is the host's, at once, after a drop and for the
player who hosts on. The table is for **each in their own game**. There, for every line:

- *After a drop* the changes made meanwhile are sent, then the two files are joined again by the join's rule.
- *When the host goes* each player's file holds everything shared so far; the next host joins with each by the same rule.
- *With a randomizer seed* both files must be of one seed and one set of rules. An Archipelago file is refused.
- *A 0.7.0 game* can't join: it is told to update.

| Value | Live | At a join | With a seed |
|---|---|---|---|
| The story | goes up as it is written | the further of the two | the game's own; each chapter's story has its row below |
| The area's flags | as they are now, to players in the same area; for a while kept for the others | either has it, in the same area only | - |
| The area's words | as they are now, to players in the same area; for a while kept for the others | the higher, in the same area only | - |
| Key items, badges, items carried and stored | +1 or -1 of each. One place emptied by two players at once gives one (the host takes the second back) | counted from the places either has emptied: what lay there, and each file's own difference from its places (sold, used, bought). Items that are used up only when neither has used any found. Never fewer than either had | the places' items are the seed's; both games must have the same list |
| Coins | the difference, then the host's count to every guest | the more of the two | - |
| Star Pieces | the difference, then the host's count to every guest | counted from the places, as badges | the seed's places |
| Shine Sprites | the difference, then the host's count to every guest | counted from the places, less 3 for each rank either has taken (both get the ranks) | the seed's places |
| Mario's level | the higher level, with its HP, FP, BP and Star Points | the same | - |
| Star Power | the higher | the higher | 100 for each star both have together, in any order |
| Crystal Stars | either has it | either has it | - |
| Mario's title, boots and hammer | the higher | the higher | - |
| Partners | joined, left or away as in the game where it happened | joined in either: in both | - |
| Partners' ranks | the higher | the higher | - |

## Words

| GSW | What | Live | At a join | With a seed |
|---|---|---|---|---|
| 1 | nights at an inn | as it is now | the higher | the same |
| 2-3 | the coins the thief took | as it is now | the higher (two bytes) | the same |
| 4 | how the save was made | as it is now | the higher | the same |
| 5-12 | when the magazine told of Pungent's double points | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 14-21 | when the magazine told of the Twilight Shop's double points | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 23-30 | when the magazine told of the Excess Express stall's double points | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 32 | the Power Bounce record, its low byte (with 35: portShareJoinWords) | as it is now | the higher | the same |
| 33-34 | the Pit's deepest floor, its sign's Star Pieces | as it is now | the higher | the same |
| 35 | the Power Bounce record, its high byte (with 32) | as it is now | the higher | the same |
| 100-107 | when Frankly began his chapter 6 reading | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 108-115 | when the contact lens was ordered | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 116-117 | Lumpy's investments, the parlor's secrets told | as it is now | the higher | the same |
| 118-125 | the badge shop's bargains | as it is now | the higher | the same |
| 150-288 | Archipelago: the slot's own items the game gave | never crosses | stays the file's own, never sent | the same |
| 301 | the can in hei_13, this visit | as it is now | the higher | the same |
| 310-448 | Archipelago: the slot's own items the server gave first | never crosses | stays the file's own, never sent | the same |
| 501-507 | the Glitz Pit's match: opponent, rule, rank before it | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 508-515 | when Mario got Yoshi's egg | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 519-564 | the Glitz Pit's points, two bytes a fighter | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 580 | Mario's rank in the Glitz Pit (lower is better) | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 651-668 | the Great Tree's Punies: following, caught, where, their count | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 721 | Whacka's bumps | as it is now | the higher | the same |
| 821-823 | the Excess Express's passengers | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 870 | the train's leg | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 1071 | tries at the fortress's locked door | as it is now | the higher | the same |
| 1121 | right doors in a row in the endless corridor | as it is now | as the player further in chapter 8 has it | by that chapter's own story |
| 1122 | keys in the Riddle Tower's stands: the eight flags from 4331 | worked out again by each game | worked out from its flags | the same |
| 1123-1124 | las_17's order, the Shadow Queen's HP | as it is now | as the player further in chapter 8 has it | by that chapter's own story |
| 1221-1223 | Bowser's stages: lives, time, power | as it is now | the higher | the same |
| 1321 | the Pit's floor now | never crosses | stays each player's own | the same |
| 1420 | the Trouble taken (with its bytes 1469 and its flags 5405) | as it is now | whole from one player | the same |
| 1421-1428 | when Trouble 7 was done | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 1429-1436 | when Trouble 12 was done | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 1437-1444 | when Trouble 13 was done | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 1445-1452 | when Trouble 15 was done | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 1453-1460 | when Trouble 20 was done | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 1461-1468 | when Trouble 26 was done | made in one: made in the other too, now on its own clock | each keeps its own; only the other has one: made here too, as long ago on this file's clock | the same |
| 1469-1474 | the Trouble taken, its bytes | as it is now | whole from one player | the same |
| 1476-1549 | a player's Trouble taken, its progress, those paid for | as it is now | whole from one player | the same |
| 1550-1565 | Wrapped: Game Overs, partners' battles | as it is now | the higher (two bytes) | the same |
| 1566-1687 | Wrapped: bosses' tries, badges worn | as it is now | the higher | the same |
| 1688-1691 | the Troubles held (with their flags) | as it is now | whole from one player | the same |
| 1692-1694 | Luigi's challenge | never crosses | stays the file's own | the same |
| 1696 | Archipelago | never crosses | stays the file's own | the same |
| 1697-1699 | what the file was paid by its device's records: their marks | never crosses | stays the file's own, never sent | the same |
| 1700-1789 | Archipelago: places checked | never crosses | stays the file's own | the same |
| 1792-1795 | Archipelago: items received | never crosses | stays the file's own | the same |
| 1801-1805 | Archipelago: items received, counted | never crosses | stays the file's own | the same |
| 1806-1833 | each partner's own HP | never crosses | stays each player's own | the same |
| 1834-1840 | each partner's own HP: whose the pouch holds | never crosses | stays each player's own | the same |
| 1841-1842 | the week the Parlor league paid | as it is now | the higher (two bytes) | the same |
| 1843-1844 | the day of Zess T.'s order | as it is now | the higher (two bytes) | the same |
| 1845-1849 | orders brought, the photo job taken | as it is now | the higher | the same |
| 1850-1854 | run rules: partners gone, benched, the one partner | never crosses | stays each player's own | the same |
| 1855 | the Pit's rest floor kept | as it is now | the higher | the same |
| 1856-1887 | combined badges | never crosses | stays each player's own | the same |
| 1888-1915 | each partner's own HP: the most | never crosses | stays each player's own | the same |
| 1916-1919 | Paper Cut's Archipelago world: the slot | never crosses | stays the file's own | the same |
| 1920-1977 | the randomizer's stamp: seed, pools, goal | never crosses | stays the file's own | the same |
| 1978-1993 | the randomizer's story of chapters 1 to 8 | only ever up | each chapter the further of the two | only there |
| 1994-1995 | the randomizer's stamp | never crosses | stays the file's own | the same |
| 1996 | the randomizer's partners a scene sent away | as it is now | both files', but for partners in the party | only there |
| 1997-2010 | the randomizer's notices, order, logic, rules | never crosses | stays the file's own | the same |
| 2011 | PM64 partners told | as it is now | both files' bits | the same |
| 2012-2018 | the partners worn | never crosses | stays each player's own | the same |
| 2019 | Bow told, Watt's stand-in | as it is now | both files' bits | the same |
| 2020 | the members' layout | as it is now | the higher | the same |
| 2021-2022 | Paper Cut's Archipelago world: items received | never crosses | stays the file's own | the same |
| 2023 | Mario alone | never crosses | stays each player's own | the same |
| 2024-2025 | PM64 bosses beaten | as it is now | both files' bits | the same |
| 2026 | Star Haven seen | as it is now | both files' bits | the same |
| 2027-2029 | Rowf's badges given | as it is now | both files' bits | the same |
| 2030 | Keelhaul Key's jump stands | as it is now | the higher | the same |
| 2031 | Twilight Town's pipe | as it is now | the higher | the same |
| 2032 | the Palace gate's pipe | as it is now | the higher | the same |
| 2033 | Mario's state in a snapshot | never crosses | stays each player's own | the same |
| 2034-2035 | the week of the treasure map seen | as it is now | the higher (two bytes) | the same |
| 2036-2037 | the week of the treasure dug up | as it is now | the higher (two bytes) | the same |
| 2038-2039 | the wanted poster taken, Prince Mush's bouts | as it is now | the higher | the same |
| 2040-2042 | the hardcore mark | never crosses | stays the file's own | the same |
| 2043 | the dojo's wins | as it is now | both files' bits | the same |
| 2044 | retired | as it is now | both files' bits | the same |
| 2045 | SPM bosses' first wins | as it is now | both files' bits | the same |
| 2046 | Sticker Star bosses' first wins | as it is now | both files' bits | the same |
| 2047 | the train's mystery now | as it is now | as the player further in chapter 6 has it | by that chapter's own story |

## Flags

A flag with no line here is shared as it is made and, at a join, set if either file has it. Places taken are
such flags. Every flag the game clears again has a line.

| GSWF | What | Live | At a join | With a seed |
|---|---|---|---|---|
| 1 | the shop's prize: given at the next talk | as it is now | either has it | the same |
| 6 | Merluvlee: put back on each visit | as it is now | either has it | the same |
| 39 | the ship under way | as it is now | as the player further in chapter 5 has it | by that chapter's own story |
| 237 | Merluvlee greeted: put back on each visit | as it is now | either has it | the same |
| 257 | the lottery's cheat talk: put back in it | as it is now | either has it | the same |
| 1176 | Frankie and Francesca helped | as it is now | as the player further in the story has it | the same |
| 1178 | the ship's arrival to come | as it is now | as the player further in chapter 5 has it | by that chapter's own story |
| 1180 | the ship at the dock to come | as it is now | as the player further in chapter 5 has it | by that chapter's own story |
| 1203 | Merlon's portent: its scene clears it | as it is now | either has it | the same |
| 1206 | Charlieton: put back on each visit | as it is now | either has it | the same |
| 1220 | Frankly's reading under way | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 1223 | the drop under Rogueport: put back on landing | as it is now | either has it | the same |
| 1227 | the parlor card shown: put back on each visit | as it is now | either has it | the same |
| 1229 | a parlor game left: put back in gor_03 | as it is now | either has it | the same |
| 1250 | Merlon greeted: put back on each visit | as it is now | either has it | the same |
| 1326 | the teleporter's ride to the fortress | as it is now | as the player further in chapter 7 has it | by that chapter's own story |
| 1334 | the Punies' secret door: its switch turns it either way | as it is now | either has it | the same |
| 1371 | Chet Rippo greeted: put back on each visit | as it is now | either has it | the same |
| 1476 | pushed out of the Red Bones' room | as it is now | as the player further in chapter 1 has it | by that chapter's own story |
| 1482 | gon_04's stairs: the switch turns them either way | as it is now | either has it | the same |
| 1774-1775 | the castle's stones taken: put back in hei_00 (open world) | as it is now | either has it | the same |
| 1803 | Koops's lesson: his scene clears it | as it is now | either has it | the same |
| 2079 | dropped into the Steeple | as it is now | as the player further in chapter 4 has it | by that chapter's own story |
| 2081 | Mario is a shadow (chapter 4) | as it is now | as the player further in chapter 4 has it | by that chapter's own story |
| 2227 | carried out by the Boos | as it is now | as the player further in chapter 4 has it | by that chapter's own story |
| 2374-2385 | the Glitz Pit's escorts and ways in to come | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2388-2389 | a match kept, its result to come | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2392-2393 | the scene after the first match, the promotion to come | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2399-2400 | the title match's scenes | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2403 | the lobby's crowd for the champion | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2440 | the yellow block: put back when broken before its step | as it is now | either has it | the same |
| 2442-2443 | the last match won, its rule kept | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2447 | the cake | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2449 | the poisoned cake on the table | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2452-2454 | the scenes left out | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2465-2487 | the fighters ranked below Mario | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2505 | the major league left | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2526 | a door moving | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2529 | the ranking kept | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2532 | the last opponent known | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 2827 | Petuni's egg given: put back outside the tree | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2830 | an orb on its pedestal | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2836 | Punio waiting at the cell | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2840-2843 | the Jabbi's mushroom, mri_05's door and orbs | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2848 | a fight lost to the Jabbies | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2856 | the second fight lost to the Jabbies | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2859 | an orb on its pedestal | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2861 | an orb on its pedestal | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2863-2865 | an orb, the bomb's scene to come, mri_15's door | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2870 | an orb on its pedestal | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 2880 | the bomb's countdown to come | as it is now | as the player further in chapter 2 has it | by that chapter's own story |
| 3125 | the ship leaving for Keelhaul Key | as it is now | as the player further in chapter 5 has it | by that chapter's own story |
| 3152 | the mango: grows again | as it is now | either has it | the same |
| 3444-3449 | the train: a scene's entry, cabins, the ghost | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 3453-3456 | the train's later rides | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 3459-3461 | the train: a cabin, where it arrived | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 3576 | the bridge's scene to come | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 3578-3583 | the train: its way back, where it stands | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 4175 | the teleporter's arrival | as it is now | as the player further in chapter 7 has it | by that chapter's own story |
| 4188-4190 | the crane's buttons | as it is now | as the player further in chapter 7 has it | by that chapter's own story |
| 4204-4205 | Peach in disguise | as it is now | as the player further in chapter 7 has it | by that chapter's own story |
| 4217 | the pixel Mario | as it is now | as the player further in chapter 7 has it | by that chapter's own story |
| 4325 | a wrong door taken | as it is now | as the player further in chapter 8 has it | by that chapter's own story |
| 4353-4354 | las_19's two switches | as it is now | as the player further in chapter 8 has it | by that chapter's own story |
| 5405-5421 | the Trouble taken, its flags (with 1420) | as it is now | whole from one player | the same |
| 5667-5699 | Chapter select: the chapter this save is in again; its kept story is that computer's | never crosses | stays the file's own | the same |
| 5700-5894 | the Troubles held, their flags (with their bytes) | as it is now | whole from one player | the same |
| 5900-5963 | clues read | as it is now | either has it | the same |
| 5964-5996 | Archipelago: the slot this file plays | never crosses | stays the file's own | the same |
| 6002-6456 | Archipelago: places checked | never crosses | stays the file's own | the same |
| 6470-6484 | randomizer: Dazzle's rewards taken (with 1726) | never crosses | stays the file's own | the same |
| 6485-6499 | Archipelago: places on a shared counter, found | never crosses | stays the file's own, never sent | the same |
| 6500-6539 | Remake rules: the Glitz Pit's last ten conditions | as it is now | as the player further in chapter 3 has it | by that chapter's own story |
| 6540-6577 | shared storage: this save's box and revision, that computer's | never crosses | stays the file's own | the same |
| 6578 | open world: the train's first ride passed by, its places still to come | as it is now | as the player further in chapter 6 has it | by that chapter's own story |
| 6579-6585 | open world: a place of that ride given later; its item goes along as any | as it is now | either has it | the same |
| 6586-6599 | the raid's week whose Star Piece the file was given | never crosses | stays the file's own, never sent | the same |
| 6600-6855 | Archipelago: items ever received | never crosses | stays the file's own | the same |
| 6856-6999 | a seed's PM64 partners: found | as it is now | either has it | the same |
| 7000-7063 | wanted posters, Prince Mush | as it is now | either has it | the same |
| 7064-7091 | members joined | as it is now | either has it | the same |
| 7092 | the Pixls looked at once | as it is now | either has it | the same |
| 7100-7155 | members' ranks | as it is now | either has it | the same |
| 7160-7175 | Super Blocks used | as it is now | either has it | the same |
| 7176 | the Ultra Stone found | as it is now | either has it | the same |
| 7177 | ranks lost given back, once a file | never crosses | stays the file's own, never sent | the same |
| 7178 | remake maps: the pipe room's pipe to Rogueport open | as it is now | either has it | the same |
| 7179 | remake maps: a file from before that pipe's switch looked at, once a file | never crosses | stays the file's own | the same |
| 7180-7181 | remake maps: the Palace's last hall reached, its pipe's scene seen | as it is now | either has it | the same |
| 7182 | remake maps: the Creepy Steeple's pipe back open | as it is now | either has it | the same |
| 7183-7184 | remake maps: ambushes over | as it is now | either has it | the same |
| 7185 | remake maps: Keelhaul Key's jump stand open | as it is now | either has it | the same |
| 7186-7187 | Remake rules: battles run from in a row | never crosses | stays each player's own | the same |
| 7188 | Frankly's thesis badge given, with the badge | as it is now | either has it | the same |
| 7189-7191 | open world: an item passed by, given back; it goes along as any item | as it is now | either has it | the same |
| 7192-7206 | partner moves found | as it is now | either has it | the same |
| 7207-7209 | open world: an item passed by, given back; it goes along as any item | as it is now | either has it | the same |
| 7210-7240 | flip secrets found | as it is now | either has it | the same |
| 7241-7270 | Luigi's partners: joined, ranks | as it is now | either has it | the same |
| 7271-7288 | a seed's finds: part of what makes the file its kind | never crosses | stays the file's own | the same |
| 7289 | a seed's Kersti waits to be found: each game sets its own file up | never crosses | stays the file's own | the same |
| 7290 | a seed's Kersti found | as it is now | either has it | the same |
| 7291 | a seed's finds set up here: taken over, this file's own partners stayed locked | never crosses | stays the file's own | the same |
| 7292 | open world: the Pirate's Grotto's floodgate up | as it is now | either has it | the same |
| 7293 | open world: the way back told to this player | never crosses | stays each player's own | the same |
| 7300-7363 | parlor medals, photo jobs | as it is now | either has it | the same |
| 7364-7399 | names heard | as it is now | either has it | the same |
| 7400-7415 | place banners shown | as it is now | either has it | the same |
| 7416-7432 | the classic randomizer's run this file was begun in | never crosses | stays the file's own | the same |
| 7433-7438 | a seed's Luigi partners found | as it is now | either has it | the same |
| 7440-7499 | field trials' medals | as it is now | either has it | the same |
| 7500-7595 | Luigi's partners' own HP | never crosses | stays each player's own | the same |
| 7600-8015 | the Pixls' gates | as it is now | either has it | the same |
| 8016-8099 | names heard | as it is now | either has it | the same |
| 8100-8131 | postgame extras | as it is now | either has it | the same |
| 8132-8147 | the Playbill's gifts claimed | never crosses | stays the file's own, never sent | the same |
| 8150 | a player's Trouble: its item picked up (with its bytes) | as it is now | whole from one player | the same |
| 8160-8167 | Legend ranks | as it is now | either has it | the same |
| 8168-8175 | the train's mysteries solved | as it is now | either has it | the same |
| 8176 | Mr. L's rematch won | as it is now | either has it | the same |
| 8180-8191 | Things bought | as it is now | either has it | the same |

## Scripts that use values with different rules

Each is judged in `tests/port/online_share_pairs.txt` (125). The ones that were wrong in 0.7.0:

- `rels/gon/src/gon_05.c gon_05_init_evt`: with a seed a friend's lock was open in your file, the key gone and the door off, as it asks for the chapter's story; that is shared now
- `rels/gor/src/gor_01.c iri_09_tentyo_talk`: the Trouble of one player had the working flags of the other's; whole from one player now
- `rels/gor/src/gor_02.c steel_coin`: the two bytes were taken apart, each the higher
- `rels/jin/src/jin_04.c irekawatta_mario`: as usu00_vivian_joinup_event, the other end of it
- `rels/las/src/las_05.c las_05_init_evt`: with a seed the key went from both files and only one had the chapter's story that keeps the door open; the story goes with it now
- `rels/las/src/las_10.c kagi1_evt`: both players' stands were full but one player's keys were counted, and the door never opened; the count is the stands' now
- `rels/tou2/src/tou_03.c evt_match`: a match kept, its rule and its opponent came from two players; the group is one player's now
- `rels/usu/src/usu_00.c usu00_vivian_joinup_event`: a player past chapter 4 became a shadow again when a friend still was one; the flag follows the story now
