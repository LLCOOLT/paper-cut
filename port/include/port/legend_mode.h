#ifndef PORT_LEGEND_MODE_H
#define PORT_LEGEND_MODE_H
/* The Legend difficulty (port/src/common/legend_mode_pc.c): the setting "difficulty" at 4, above the
 * Challenges tab's Expert. Off by default; picked where any difficulty is (Gameplay > Difficulty, the new file's
 * Adventure setup, the Start menu's Difficulty row, Challenges > Rule sets' Legend preset).
 *
 *   - enemies have 3x their HP (at most 999) and hit 3x as hard (gameplus_pc.c's percentages);
 *   - ordinary fights' enemies use their Master Quest move sets where the curated set has one: the statuses their
 *     hits give, the statuses they start with, their element and piercing (never its formations, its HP or attack
 *     changes, nor its variants: the HP and attack are Legend's own 3x; master_quest_aurora.c);
 *   - only a Superguard fully blocks: a plain Guard takes its 1 off after the 3x, not before (battle_damage.c), so
 *     a guarded hit is 3x - 1, never 0;
 *   - PORT_LEGEND_ITEMS items a battle for Mario's side together; then the Items command is greyed with its reason
 *     (battle_seq_command.c);
 *   - no running from a boss (the story's bosses, by unit kind): Run Away greyed with the game's own "can't run";
 *   - no Game Over retry (Retry on Game Over and Retry this battle are refused).
 * A mode's own scaling (portDifficultyOverride: the Pit of 1000, Glitz Pit careers) replaces it while it runs.
 *
 * The reward: a file played on Legend from its new game carries the mark in its save block ("legend=1"; "legend=2"
 * once the story is finished on it), drawn as a gold "Legend" chip on its card in the file select, and finishing
 * the story so earns the bonus achievement "Living Legend" (counter "legend_story"). Turning Legend off on the file,
 * even for a moment, loses the mark for good. */
#ifdef __cplusplus
extern "C" {
#endif

struct BattleWork;
struct BattleUnit;

#define PORT_LEGEND_DIFFICULTY 4 /* "difficulty"'s value */
#define PORT_LEGEND_PERCENT 300  /* enemy HP and attack */
#define PORT_LEGEND_ITEMS 3      /* items a battle */
#define PORT_LEGEND_ITEMS_REASON 0x55 /* the greyed Items command's reason (battle_seq_command.c _get_msg) */

/* "difficulty" is Legend (the player's setting, whatever a mode does) */
int portLegendModeSet(void);
/* its rules apply now: Legend, and no mode's own scaling in place of it */
int portLegendModeOn(void);
/* the battle's items used by Mario's side reached the limit: the Items command greyed */
int portLegendModeItemsShut(struct BattleWork* wp);
/* the battle has a boss in it: Run Away greyed */
int portLegendModeNoEscape(struct BattleWork* wp);
/* an enemy's hit on Mario's side was guarded (a plain Guard): Legend takes the guard's 1 off after the 3x */
int portLegendModeGuardLate(struct BattleUnit* attacker, struct BattleUnit* target, unsigned flags);
/* the greyed Items command's message ("pc_legend_items"), or NULL for another tag (msgdrv.c) */
const char* portLegendModeMsg(const char* tag);
/* each game frame (gameplus_pc.c): the mark held since the new game, the story's end */
void portLegendModeFrame(void);
/* the mark for a save's block (save_files.cpp): 0 none, 1 played on Legend from the new game, 2 the story finished
 * so; newFile: the file's first save (its name entry); oldMark: the block's before */
int portLegendModeMark(int newFile, int oldMark);
/* the file's mark in slot (0-3), from its save block (save_files.cpp; 0 in a build without it) */
int portSaveFilesLegendMark(int slot);

#ifdef __cplusplus
}
#endif

#endif
