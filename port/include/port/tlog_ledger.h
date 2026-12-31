#ifndef PORT_TLOG_LEDGER_H
#define PORT_TLOG_LEDGER_H

/* Two Journal treats (0.7.1), each its own setting, on by default (port/settings/features/tlog_ledger.cpp: Journal >
 * Notes):
 *
 * Defeat counts ("tattle_counts"; port/src/common/tlog_counts_pc.c, drawn by port/src/aurora/tlog_gold_aurora.c):
 *   every enemy page of the Tattle Log says how many of that foe this save file has defeated: the Thousand-Year
 *   Door's cards (the Journal's and Goombella's in battle), and the Paper Mario 64, Super Paper Mario and Sticker
 *   Star pages. At PORT_TLOG_GOLD the page's picture frame turns gold: the card's own frame (win.tpl's 0x37, from the
 *   disc) drawn again through a gold ramp, its lines a deep bronze, nothing drawn from scratch.
 *   A defeat is counted where the game counts one (battle_damage.c, as the lifetime stats are), for the page the foe
 *   is on: a Paper Mario 64 or Super Paper Mario enemy on its own page, not its host's; a Star Haven boss of Super
 *   Paper Mario or Sticker Star once per fight won. Not counted in replays, battle puzzles, a turn played back, or by
 *   an online guest in the host's world (the stats' rule, port/include/port/stats.h).
 *   Kept per save file beside the memory card as the stats are (<user>/TattleCounts/<game id>/file<n>.txt, "name="
 *   first, then "<key> <count>" lines; port/include/port/record_file.h): the card's own words have no room (Paper
 *   Cut's GSWs are all taken, port/include/port/save_words.h, and a count to 100 for some 400 foes needs 350 bytes),
 *   and the save stays the GameCube's and Dolphin's.
 *   Keys: "t<unit kind>" (the Thousand-Year Door's), "p:<English>" (a PM64 enemy or newcomer), "pb:<tattle key>" (a
 *   PM64 boss entry), "s:<English>" (an SPM enemy), "sb:<key>" (an SPM boss), "xb:<key>" (a Sticker Star boss).
 *   Logs "[tlog] defeated <key>: <n>" (and "... gold" at PORT_TLOG_GOLD).
 *
 * Where it's sold ("shop_ledger": 0 off, 1 the shops visited, 2 every shop; port/src/common/shop_ledger_pc.c): an
 *   item's or badge's description (the Items and Badges pages, the Journal's Badge and Recipe logs, the shops' help)
 *   ends with the shops that sell it and their prices: "Sold: Rogueport 5 coins, Dazzle 3 Star Pieces". Each shop's
 *   stock is read from the game's own tables as the shop opens (evt_shop_setup's shelves, after an Archipelago seed's
 *   or the randomizer's shop shuffle has written them; the badge shops' lists as winmgr.c fills them), so what is
 *   listed is what that shop sold the last time it was visited on this file. "Every shop" adds the shops not
 *   visited yet from their tables on the disc, only on a file with no shuffle (a randomizer or Archipelago file
 *   lists the shops it has visited alone: their tables on the disc aren't what it sells). Kept per save file as above
 *   (<user>/ShopLedger/<game id>/file<n>.txt). Logs "[ledger] <shop>: <n> items" as a shop is read, and
 *   "[ledger] <item> (0x<id>): <line>" as a description shows it. */

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_TLOG_GOLD 100

struct BattleUnit;
struct WindowWork;

/* --- Defeat counts ------------------------------------------------------------------------------------------- */
int portTlogCountsOn(void);
/* practice_pc.c's portPracticeFileLoaded: this file's counts read (a new game: its own, the old set aside) */
void portTlogCountsFileLoaded(void);
/* battle_damage.c: unit defeated (an enemy's kind); counted for its page */
void portTlogDefeated(const struct BattleUnit* unit);
/* a whole fight won counts its page once: prefix ("sb:", "xb:") and the entry's key */
void portTlogCountKey(const char* prefix, const char* key);
/* battle.c BattleEnd: what changed is written */
void portTlogCountsFlush(void);
void portTlogCountsFileDone(void); /* the file's record is over with, written or not (portFileRecordsFlush) */
/* the page a battle unit counts for: 1 and its key; 2 a page's foe with no entry (counted nowhere); 0 none */
int portTlogUnitKey(const struct BattleUnit* unit, char* key, int size);
/* this file's count for a key; for the Thousand-Year Door's log, a unit kind's */
int portTlogCount(const char* key);
int portTlogCountKind(int kind);

/* --- the pages' side (Aurora: tlog_gold_aurora.c) --- */
/* win_log.c monosiri_disp: the card of unit kind kind at (x, y) (its picture frame's palette tpl, the game's
   TEXPalette*; alpha: the picture's): the count right of the picture, and the gold frame at PORT_TLOG_GOLD */
void portTlogCardDisp(int kind, float x, float y, int alpha, void* tpl);
/* the books' pages (pm64_journal_aurora.c, tattle_sisters_aurora.c): the gold frame round the picture's room (x,
   top: its top-left, w x h), drawn before the picture; and the count's line ("Defeated: 12", the game's encoding),
   NULL with the setting off */
void portTlogPageFrame(struct WindowWork* wp, const char* key, float x, float top, float w, float h);
const char* portTlogPageLine(const char* key, char* out, int size);
/* the PM64 page's entry i's key (enemies, then newcomers, then bosses), into out; NULL none */
const char* portTlogPm64PageKey(int page, char* out, int size);

/* --- the boss modules' (Aurora) ---------------------------------------------------------------------------- */
/* pm64_bosses_aurora.c: a boss unit's entry key (as portTlogUnitKey's return), boss entry i's key */
int portPm64BossDefeatKey(const struct BattleUnit* unit, char* out, int size);
const char* portPm64BossEntryKey(int i, char* out, int size);
/* spm_bosses_aurora.c, ss_bosses_aurora.c: the key of the Star Haven boss whose fight is on (NULL none) */
const char* portSpmBossFightKey(void);
const char* portSsBossFightKey(void);

/* --- Where it's sold ----------------------------------------------------------------------------------------- */
int portShopLedgerMode(void);
void portShopLedgerFileLoaded(void);
/* evt_shop.c evt_shop_setup: the six shelves as the shop opens (item ids and prices; sold[i]: the shelf sells
   nothing now, an Archipelago seed's one-off item bought) */
void portShopLedgerShelves(const char* map, const int* items, const int* prices, const int* sold, int count);
/* winmgr.c winMgrSelectEntry: a shop's list (rawType: the type asked for, PORT_SELECT_MERCHANT...; type: the
   window's 11 badge shop, 13 Dazzle, 14 Charlieton, 15 the Pit's Charlieton, 16 the Pianta Parlor), its rows
   (WinMgrSelectItem, stride bytes apart) */
void portShopLedgerList(long long rawType, int type, const void* items, int count, int stride);
/* badge_numbers_pc.c: an item's ledger, lines of about cols columns (the game's encoding), added to out (a line
   break first when out has text); 0 when it has none (not sold where it's known, or the setting off) */
int portShopLedgerLines(int item, char* out, int size, int cols);
/* the Aurora side's way to a REL table by the game's name ("gor/gor_01::goods_list") as the disc has it (NULL: none,
   or headless); set by tlog_ledger.cpp */
extern const void* (*gPortShopLedgerTable)(const char* name);
/* the same side's: 1 when this start's shops sell what their tables on the disc have (no Archipelago seed loaded) */
extern int (*gPortShopLedgerDiscStock)(void);

#ifdef __cplusplus
}
#endif

#endif
