#pragma once
/* Paper Cut's own words in the save: every GSW (byte), GSWF (flag), LSW or LSWF a port feature keeps in
 * GlobalWork past what the game uses, in one table, so two features never share one.
 *
 * The game names GSWs up to 1474 and GSWFs up to 5666 (include/evt/evt_story.h); the words below are past
 * those, or (Archipelago) where the TTYD AP mod has always kept them, and AP_GIVEN and AP_COPIED in two long gaps
 * between the game's own (online_share.h's FREE: no script of the game's touches them, online_share.py --check). A
 * feature takes its words from here
 * (PORT_<KIND>_<NAME>_FIRST/_LAST), and asserts its own layout fits (_Static_assert / static_assert).
 * Chapter select's end puts the file's words back as they were: a range for something Mario keeps (a prize, a rank, a
 * record) goes into chapters_aurora.c's kPortWordsStay or kPortFlagsStay as well.
 * tools/port/save_words.py --check (local CI's audits) fails when two ranges overlap, a range leaves its kind's
 * bounds or the game's, or a word's number turns up in port code outside this table.
 *
 * GSW 1796 to 1800 look free and aren't: online play up to 0.7.0 takes any of 1792 to 1805 in use for an Archipelago
 * slot's file (statesync_pc.c, fileKind) and turns its player away.
 *
 * X(kind, name, first, last, what): inclusive; kind GSW, GSWF, LSW or LSWF. Keep it sorted by kind and first. */
#define PORT_SAVE_WORDS(X)                                                                                   \
    X(GSW, AP_GIVEN, 150, 288, "Archipelago: the places (a bit each, by location id) whose item, this slot's own, the game gave on this file") \
    X(GSW, AP_COPIED, 310, 448, "Archipelago: the places still to be found whose item, this slot's own, came from the server on this file") \
    X(GSW, PLAYER_TROUBLE, 1476, 1549, "Player Troubles: the one taken, its progress, the 26 paid for (0.6.0)")  \
    X(GSW, WRAPPED, 1550, 1687, "Your TTYD Wrapped: Game Overs, partners, boss tries, badges worn (wrapped.h)") \
    X(GSW, TROUBLES_MORE, 1688, 1691, "Several Troubles at once: who holds the working flags now, the three held (troubles_more.h)") \
    X(GSW, LUIGI_CHALLENGE, 1692, 1694, "Luigi's challenge: the BP it added, BP added and since traded away, on for this file (luigi_challenge.h, 0.7.1)") \
    X(GSW, AP_DIRTY, 1696, 1696, "Archipelago: AP mod's dirty bits (0x10 replay items; 0x40 built-in start stats)") \
    X(GSW, FILE_PAY, 1697, 1699, "one-time rewards counted on the device: the mark of the last payment this file got, 12 bits a kind (file_pay_aurora.c)") \
    X(GSW, AP_LOCATIONS, 1700, 1789, "Archipelago: the AP mod's location checks (troubles, presents)")        \
    X(GSW, AP_RECEIVED, 1792, 1795, "Archipelago: the received items' index (u32)")                           \
    X(GSW, AP_COUNTERS, 1801, 1805, "Archipelago: items ever received, counted (5 kinds)")                    \
    X(GSW, LOOK_HP, 1806, 1833, "each partner's own HP: a look's (partner, PM64 partner, Pixl) HP + 1 while put away (look_hp.h, 0.6.0)") \
    X(GSW, LOOK_HP_POUCH, 1834, 1840, "each partner's own HP: per place, the look whose HP the pouch holds + 1 (0: not yet)") \
    X(GSW, SIDE_JOBS, 1841, 1849, "side jobs: Parlor league's week paid (u16), Zess T.'s order day (u16), orders done, photo job (side_jobs.h)") \
    X(GSW, RUN_RULES, 1850, 1854, "run rules: partners gone (permadeath), benched, chapters with a first partner (u16), the one partner (run_rules.h)") \
    X(GSW, PIT_KEPT, 1855, 1855, "the Pit of 100 Trials: the rest floor left by its pipe, kept for the next visit (pit_return.h)") \
    X(GSW, BADGE_BUILDER, 1856, 1887, "badge builder: each combined badge's two badges (16 x 2, the badge's index + 1; 0.6.0)") \
    X(GSW, LOOK_HP_MAX, 1888, 1915, "each partner's own HP: a look's max HP when it was put away") \
    X(GSW, PCAP_SLOT, 1916, 1919, "Paper Cut's own Archipelago world: the slot this file plays (its seed's and slot's hash, u32; 0 none; ap_native.h)") \
    X(GSW, OPEN, 1920, 2010, "open world (randomizer): magic, stage, pools, goal, seed, tracks, order, rules") \
    X(GSW, PM64, 2011, 2019, "PM64/members: told bits (2011, Bow 2019 b0), worn per engine (2012..2018: 0 TTYD, 1..8 PM64, 9..21 Pixl, 22..27 Luigi's partners), Mowz stand-in (2019 b7)") \
    X(GSW, MEMBERS, 2020, 2020, "standalone members layout version (0 before, 1 first migration, 2, 3 own pages, 4 Luigi's partners as members; members.h)") \
    X(GSW, PCAP_RECEIVED, 2021, 2022, "Paper Cut's own Archipelago world: the slot's items given on this file (u16; its own, not the TTYD slot's AP_RECEIVED)") \
    X(GSW, ALONE, 2023, 2023, "Mario alone: b0 the partner rests, none follows or fights (alone.h, 0.7.0)") \
    X(GSW, PM64_BOSSES, 2024, 2025, "PM64 bosses: each fight beaten on this file (12: 2024 b0..7, 2025 b0..3)") \
    X(GSW, PM64_HAVEN, 2026, 2026, "PM64 Star Haven room: its arrival scene seen (b0; the Lab pm64_integration)") \
    X(GSW, PM64_GIFT, 2027, 2029, "PM64 save's badges: each given in Rowf's parcel (badge index i: 2027 + i / 8, bit i % 8)") \
    X(GSW, KEELHAUL, 2030, 2030, "remake maps: Keelhaul Key's jump stands switch")                            \
    X(GSW, TWILIGHT_PIPE, 2031, 2031, "remake maps: Twilight Town's shortcut pipe found from the Trail's end") \
    X(GSW, PALACE_PIPE, 2032, 2032, "remake maps: the Palace of Shadow gate's pipe back up, found from the last hall's (GitHub #76)")     \
    X(GSW, LOAD_MODES, 2033, 2033, "quick resume/autosave: Mario's state a snapshot keeps (back strip, Tube, Boat, Paper, Peach; 0 live; cardmgr.c)") \
    X(GSW, B2_ADVENTURE, 2034, 2039, "ballot 2: treasure map week seen and week dug (u16 each), the wanted poster taken + 1, Prince Mush's bouts won (b2_adventure.h)") \
    X(GSW, HARDCORE, 2040, 2042, "remix modes: the hardcore mark (0xC5) and its id (since 0.4.0)")            \
    X(GSW, PM64_DOJO, 2043, 2043, "PM64 dojo in Star Haven: each fight's first win (b0 Chan, b1 Lee, b2..b4 The Master's rounds), b5 the welcome heard, b6 the Diploma's badge given (pm64_dojo_aurora.c)") \
    X(GSW, LUIGI_PARTNERS, 2044, 2044, "retired 0.7.0: was Luigi's partners' bitmask of places wearing them; read once by the members migration (layout 4), then 0") \
    X(GSW, SPM_BOSSES, 2045, 2045, "SPM bosses in Star Haven: each one's first win (b0 O'Chunks, b1 Mimi, b2 Dimentio, b3 Fracktail, b4 Francis, b5 Mr. L, b6 Bonechill, b7 Count Bleck; spm_bosses.h)") \
    X(GSW, SS_BOSSES, 2046, 2046, "Sticker Star bosses in Star Haven: each one's first win (b0 Megasparkle Goomba, b1 Tower Power Pokey, b2 Gooper Blooper, b3 Petey Piranha, b4 Mizzter Blizzard, b5 Kamek, b6 Bowser Jr., b7 Bowser; ss_bosses.h)") \
    X(GSW, EXPRESS_MYSTERY, 2047, 2047, "Excess Express mysteries: current ride's mystery and step (express_mysteries.h)") \
    X(GSWF, CHAPTER_REPLAY, 5667, 5699, "Chapter select: the chapter this save is in the middle of again (4 bits, 0 none), its kit, its Playbill, the file's own number (27 bits; chapters_aurora.c, 0.7.1)") \
    X(GSWF, TROUBLES_MORE, 5700, 5894, "Several Troubles at once: each held one's working flags and bytes put aside (3 x 65)") \
    X(GSWF, CLUE_NOTEBOOK, 5900, 5963, "the clue notebook: each clue read on this file (5900 + its index; clue_notebook.h)") \
    X(GSWF, AP_SLOT, 5964, 5996, "Archipelago: the slot this file plays (its room's seed and slot, hashed: 32 flags), then b32 the player said it isn't that slot's (ap_native.h, 0.7.1)") \
    X(GSWF, AP_LOCATIONS, 6002, 6456, "Archipelago: the AP mod's location checks (recipes 6400..6456)")      \
    X(GSWF, RANDO_DAZZLE, 6470, 6484, "randomizer: which of Dazzle's fifteen rewards this file took (6470 + n; GSW 1726 counts them; rando_pool.h, 0.7.2)") \
    X(GSWF, AP_PLACES, 6485, 6499, "Archipelago: places the AP mod counts on a counter they share, each found (ap_place_flags.h)") \
    X(GSWF, GLITZ_RULES, 6500, 6539, "remake rules: the Glitz Pit's last ten conditions, 4 flags each, the newest first (0 none, else its index in the rules + 1); two files' may meet online, so any value is checked (0.7.1)") \
    X(GSWF, SHARED_BOX, 6540, 6577, "shared storage: the box this save's stored items are the list of (16 bits) and its revision (22 bits; shared_storage_pc.c, 0.7.1)") \
    X(GSWF, RAID_WEEK, 6586, 6599, "raids: the last week whose Star Piece this file was given, + 1 (14 bits; raid_aurora.c)") \
    X(GSWF, AP_EVER, 6600, 6855, "Archipelago: item ever received (6600 + its id 1..255)")                        \
    X(GSWF, PCAP, 6856, 6999, "Paper Cut's own Archipelago world (and a seed's PM64 partners): the file's mark, the gated kinds, each kind's rows found (ap_native.h; 6002.. before, among the AP mod's flags)") \
    X(GSWF, B2_ADVENTURE, 7000, 7063, "ballot 2: wanted posters read, beaten and paid (7000..7023), Prince Mush beaten, his prize, his two letters (7030..7033; b2_adventure.h)") \
    X(GSWF, MEMBER_JOINED, 7064, 7091, "standalone members joined (7064 + m - 1; 7064..7070 reserved, 7071..7078 PM64, 7079..7091 Pixls; members.h)") \
    X(GSWF, PIXL_JOIN_SEEN, 7092, 7092, "Pixls: this file looked at once for the Pixls it had before they were won from bosses (spm.h)") \
    X(GSWF, MEMBER_RANK, 7100, 7155, "standalone members rank thermometer (member m: Super 7100+2(m-1), Ultra 7101+2(m-1); members.h)") \
    X(GSWF, SUPER_BLOCKS, 7160, 7175, "Super Blocks 0..15 used on this file (rank_blocks.h)") \
    X(GSWF, ULTRA_STONE, 7176, 7176, "Ultra Stone found on this file (rank_blocks.h)") \
    X(GSWF, RANK_MEND, 7177, 7177, "partner ranks lost to the shared-rank bug checked and given back once (rank_mend_pc.c, #149)") \
    X(GSWF, PIPE_ROOM, 7178, 7179, "remake maps: the pipe room's pipe to Rogueport opened (7178); a file from before its switch looked at (7179; 0.7.1)") \
    X(GSWF, PALACE_HALL, 7180, 7181, "remake maps: the Palace of Shadow's last hall reached at story 400 or later (7180), its new pipe's scene seen (7181; 0.7.1)") \
    X(GSWF, STEEPLE_PIPE, 7182, 7182, "remake maps: the Creepy Steeple's pipe back from Twilight Town open (0.7.1)") \
    X(GSWF, AMBUSHES, 7183, 7184, "remake maps: the remake's ambushes over, the bush's in Petal Meadows (7183) and the Bulky Bob-omb's in the Pirate's Grotto (7184; 0.7.1)") \
    X(GSWF, KEELHAUL_STAND, 7185, 7185, "remake maps: Keelhaul Key's blue jump stand open (0.7.1)") \
    X(GSWF, RUN_STREAK, 7186, 7187, "remake rules: how often Mario ran away in a row, 0 to 3 (7186 the low bit; 0.7.1)") \
    X(GSWF, THESIS_GIVEN, 7188, 7188, "Frankly's thesis badge given (field_study.h)") \
    X(GSWF, OPEN_LATE_PLACES, 7189, 7191, "open world: a place the story passed in files up to 0.7.0, given back once: Flavio's cola, the driver's Autograph, the Moon Stone (and 7207; open_world_pc.c)") \
    X(GSWF, MOVE_ITEMS, 7192, 7206, "randomizer: partner moves as items: 7192 the file gates them, 7193 + the move (0..13) learned (move_items.h)") \
    X(GSWF, OPEN_RIDE_PLACES, 6578, 6585, "open world: the train's first ride was passed by at Poshley Heights (6578), and the places it never gave, given since (open_world_pc.c)") \
    X(GSWF, OPEN_FLOODGATE, 7292, 7292, "open world: the Pirate's Grotto's floodgate is up (open_world_pc.c)") \
    X(GSWF, OPEN_HOME_TOLD, 7293, 7293, "open world: the way back to Rogueport was told (open_world_pc.c)") \
    X(GSWF, OPEN_LATE_MORE, 7207, 7209, "open world: the same for the Sun Stone, the train's shelf and the Atomic Boo's drop (open_world_pc.c)") \
    X(GSWF, FLIP_SECRETS, 7210, 7240, "flip-only secrets: each room's found on this file (7210 + the room's index 0..30; flip_secrets.h)") \
    X(GSWF, LUIGI_PARTNERS, 7241, 7270, "Luigi's partners (superluigi.h): joined 7241+f-1, rank thermometer 7247+2(f-1) (Super) / 7248+2(f-1) (Ultra), offered (his not-yet line heard) 7259+f-1, ready notice told 7265, f = 1..6") \
    X(GSWF, RANDO_FINDS, 7271, 7291, "randomizer: the open-world file's more finds (7271 + rando_gen.h's Find bit 0..9) and badge maker slots (7281 + slot 0..7); 7289 Kersti waits to be found, 7290 found; 7291 the file's finds are set up (rando_pool.h)") \
    X(GSWF, RANDO_RUN, 7416, 7438, "randomizer: a classic run's file with finds: begun in a run (7416) and its 16-bit mark (7417..7432), Luigi's partners found (7433 + f-1; rando_pool.h)") \
    X(GSWF, SIDE_JOBS, 7300, 7363, "side jobs: Parlor medals (7300..7311), photo jobs shot and paid (7320..7351; side_jobs.h)") \
    X(GSWF, WHO_NAMES_MORE, 7364, 7399, "Who's speaking: the people heard named on this file, ids 84..119 (7364 + id - 84; who_speaks_people_pc.c)") \
    X(GSWF, PLACE_BANNERS, 7400, 7415, "place banners: each first visit's banner of Paper Cut's shown on this file (7400 + its index 0..7; place_names_aurora.c)") \
    X(GSWF, FIELD_TRIALS, 7440, 7499, "partner field trials: each trial's medals paid on this file (3 a trial, 20 trials; field_trials.h)") \
    X(GSWF, LOOK_HP_LUIGI, 7500, 7595, "Luigi's partners' own HP: HP+1 and max HP while put away, 8 flags a byte (6 x 2 bytes; look_hp.h)") \
    X(GSWF, PIXL_GATES, 7600, 8015, "Pixls v2: each Pixl's own gates (32 a Pixl: 8 solved, 8 rewards thrown out, 16 taken; pixl.h, 0.6.0)") \
    X(GSWF, WHO_NAMES, 8016, 8099, "Who's speaking: the people heard named on this file, ids 0..83 (8016 + id; who_speaks_people_pc.c)") \
    X(GSWF, POSTGAME, 8100, 8131, "postgame extras: Whacka, newsletter, quiz, crane, champion, Nighttail, the Atomic Dark Boo, the chapter 4 apologies") \
    X(GSWF, PLAYBILL_GIFTS, 8132, 8147, "the Playbill: each gift claimed on this file (8132 + its place in playbill_aurora.c's kGiftFlags)") \
    X(GSWF, PLAYER_TROUBLE, 8150, 8150, "Player Troubles: the hidden item picked up (0.6.0)") \
    X(GSWF, LEGEND, 8160, 8167, "Legend rank: each partner's (8160 + its party id 1..7; legend_rank.h, 0.6.0)") \
    X(GSWF, EXPRESS_MYSTERY, 8168, 8175, "Excess Express mysteries: each mystery solved on this file (8168 + index 0..7; express_mysteries.h)") \
    X(GSWF, SPM_REMATCH, 8176, 8176, "SPM bosses: Mr. L's rematch, Brobot L-type, won on this file (its badge given; spm_bosses_aurora.c)") \
    X(GSWF, SS_THINGS, 8180, 8191, "Sticker Star's Things: each bought from the collector in Star Haven (8180 + its index 0..10; ss_things.h)")

/* The game's own last words, and each kind's size */
#define PORT_GAME_GSW_LAST 1474
#define PORT_GAME_GSWF_LAST 5666
#define PORT_GSW_COUNT 2048
#define PORT_GSWF_COUNT 8192

#define PORT_SAVE_WORD_ENUM_(kind, name, first, last, what) \
    PORT_##kind##_##name##_FIRST = (first), PORT_##kind##_##name##_LAST = (last),
enum { PORT_SAVE_WORDS(PORT_SAVE_WORD_ENUM_) PORT_SAVE_WORDS_END_ };
#undef PORT_SAVE_WORD_ENUM_
/* PIPE_ROOM's two */
#define PORT_GSWF_PIPE_ROOM_ROGUEPORT PORT_GSWF_PIPE_ROOM_FIRST
#define PORT_GSWF_PIPE_ROOM_SEEN PORT_GSWF_PIPE_ROOM_LAST
/* PALACE_HALL's two, AMBUSHES' two and one of GLITZ_RULES' ten */
#define PORT_GSWF_PALACE_HALL_REACHED PORT_GSWF_PALACE_HALL_FIRST
#define PORT_GSWF_PALACE_HALL_SCENE PORT_GSWF_PALACE_HALL_LAST
#define PORT_GSWF_AMBUSH_BUSH PORT_GSWF_AMBUSHES_FIRST
#define PORT_GSWF_AMBUSH_GROTTO PORT_GSWF_AMBUSHES_LAST
#define PORT_GLITZ_RULES_KEPT 10
#define PORT_GLITZ_RULES_BITS 4
/* Compatibility alias for Pixls' slice of MEMBER_JOINED (7079..7091) */
#define PORT_GSWF_PIXL_JOINED_FIRST (PORT_GSWF_MEMBER_JOINED_FIRST + 15)
#define PORT_GSWF_PIXL_JOINED_LAST PORT_GSWF_MEMBER_JOINED_LAST
