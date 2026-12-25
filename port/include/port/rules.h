#ifndef PORT_RULES_H
#define PORT_RULES_H
#include <stddef.h>

/* The Switch remake's rule changes and the players' rule wishes
 * (port/src/common/rules_pc.c), each its own setting, off by default, all
 * marked "changes play" (Console-accurate mode locks them; online sends
 * them with the host's settings). Read them with portGameplus("<key>"); the
 * game code calls the hooks below from small TARGET_PC blocks. Controls:
 * port/settings/features/rules.cpp. */

#ifdef __cplusplus
extern "C" {
#endif

struct BattleWork;
struct BattleUnit;
struct BattleWeapon;

/* gameplus_pc.c portGameplusDeclare: declares the settings below. */
void portRulesDeclare(void);
/* gameplus_pc.c portGameplusFrame: data tables in or out, the Trouble and
 * boss-coin bookkeeping. */
void portRulesFrame(void);

/* --- Remake item and badge data --- */
/* sac_muki.c (Power Lift, "rules_power_lift"): a gauge's step per arrow hit. */
float portRulesPowerLiftStep(float step);
/* sac_genki.c (Sweet Treat, "rules_sweet_treat"): its Poison Mushrooms. */
int portRulesSweetTreatPoisons(int count);
/* battle_item_data.c (Mystery, "rules_mystery_box"): the roulette's table
 * (zero-ended), given the game's own; and the item it stops on. */
const int* portRulesMysteryTable(const int* original);
int portRulesMysteryPick(const int* table);
/* gor_03.c (lottery, "rules_lottery"): the first prize for rank 0 or 1. */
int portRulesLotteryPrize(int rank, int item);
/* battle_damage.c ("rules_hazard_pierce"): TRUE when this attack is a stage
 * hazard's (the system unit's) and goes through defense. */
int portRulesHazardPierces(struct BattleUnit* attacker);
/* battle_damage.c BattleDamageDirect ("rules_deep_sleep"): the percent chance a hit wakes the sleeping target, given
 * the game's; attackerId: BattleDamageDirect's (-5: damage that is no attack), weapon: BattleCheckDamage's (NULL: the
 * damage came another way), hurt: the HP and FP it takes. */
int portRulesWakeChance(int percent, int attackerId, const struct BattleWeapon* weapon, const struct BattleUnit* target,
                        int hurt);
/* battle_stage_object.c: which of the stage's weapons this is (PORT_WAKE_*, port/battle_rules_data.h), -1 none */
int portStageWakeId(const struct BattleWeapon* weapon, int targetAlliance);
/* "rules_enemy_levels": an enemy's level for its Star Points, its statuses' odds and the crowd, given the game's (0
 * stays 0): the linked remake's; the game's without one. (What goes by the level in the field keeps the game's.) */
int portRulesEnemyLevel(int kind, int level);
/* battle_damage.c BattleSetStatusDamageFromWeapon ("rules_status_turns"): the turns an attack's status lasts (type 1
 * sleep, 2 stop, 4 poison), given the weapon's and its chance: fewer for an enemy's poison, a Dayzee's or Bonetail's
 * sleep and X-Yux's stop. */
int portRulesStatusTurns(const struct BattleUnit* attacker, int type, int time, int chance);
/* battle_damage.c BattleSetStatusDamage ("rules_glitz_clear_head"): TRUE when a status (type 5, confusion) misses
 * Mario or his partner without a roll: a Glitz Pit match with a condition. */
int portRulesClearHead(const struct BattleUnit* target, int type, int time);
/* battle.c BattleMajinaiCheck ("rules_merlee_99"): what the roll for Merlee's next charm runs to, given the game's 100
 * and the Star Points charm's share of it: without that share at level 99. */
int portRulesMerleeRange(int range, int starShare, int level);
/* battle_audience.c ("rules_audience_gifts"): how many items the crowd may throw until the next enemy turn, given the
 * game's roll (asked with -1 when the rule rolls instead: portRulesThrowRuled); what a member of a type throws, given
 * the game's list ({item, weight} pairs ended by item 0); TRUE when the item picked isn't thrown after all. */
int portRulesThrowRuled(void);
int portRulesThrowMax(int now);
const int* portRulesThrowTable(int type, const int* table);
int portRulesThrowDropped(int item);
/* --- "rules_hurt_mercy": the theatre goes easier on a hurt Mario; each rolls only with the rule on --- */
/* battle_audience.c BattleAudienceItemOn: the item a member of this type is about to throw (0: from its list), changed
 * to a heart, or -1 when it throws nothing after all */
int portRulesMercyThrow(int type, int item);
/* battle_event_cmd.c btlevtcmd_WeaponAftereffect: the walls about to fall, those that would hit Mario taken back; TRUE
 * when the nozzles that aim at him don't fire */
void portRulesMercyWalls(int* a1, int* a2, int* b);
int portRulesMercyNozzle(void);
/* battle_stage_object.c _object_fall_attack: what falls on target in place of the thing picked; and the coins */
enum { PORT_MERCY_FALL_NONE, PORT_MERCY_FALL_FORK, PORT_MERCY_FALL_WATER, PORT_MERCY_FALL_COINS };
int portRulesMercyFall(const struct BattleUnit* target, int hasFork, int hasWater);
void portRulesMercyCoins(float x, float y, float z);
/* battle_stage_object.c: TRUE when the nozzles' type is known, isn't fog, and one of them aims at Mario's side */
int portStageNozzleAtMario(void);
/* battle_audience.c ("remake_balance"): what Appeal's Star Power counts from, given the game's 25; and this game's
 * own base (25, or the linked remake's), which an online host sends (portStateSyncRules071). */
int portRulesAppealBase(int base);
int portRulesAppealOwn(void);
/* evt_shop.c: a shop's own selling prices in the item table (1) or out again (0): "rules_badge_prices" waits */
void portRulesShopPrices(int in);
/* battle_audience.c BattleAudience_ApRecoveryBuild ("remake_balance"): a move's Star Power in hundredths and its chance
 * of a BINGO point by the linked remake's numbers; 0 (nothing set) without them, and in an online session (each game
 * its own copy, or none): portStarPowerRemake then. battle_event_cmd.c: the move whose Stylish was done. */
struct StarPowerInfo;
struct BattleWeapon;
int portStarPowerLinked(const struct StarPowerInfo* info, int* gain, int* bingoChance);
void portStarPowerStylish(const struct BattleWeapon* weapon);
/* winmgr.c, evt_win.c ("rules_pit_shop"): what an item costs at the Pit's Charlieton. */
int portRulesPitPrice(int item, int buy, int floor);
/* the shop's lines in an online host's settings (portStateSyncRuleValue); how many bytes */
size_t portRulesPitShare(char* out, size_t cap);
/* battle_actrecord.c ("rules_glitz_conditions"): the partner's moves the Iron Adonises' condition counts. */
struct BattleWorkActRecord;
int portRulesPartnerMoves(int fpMoves, int attacks, int supports);
/* battle_seq_end.c: a battle was won (boss coins, "rules_boss_coins"; not in a mode's battle: a refight pays
 * none). */
void portRulesBattleWon(struct BattleWork* wp);
/* the boss coins the last portRulesBattleWon paid (0: none); battle_seq_end.c shows them on the results screen (0 too
 * when the bounty falls as coins instead, below) */
int portRulesBossCoinsPaid(void);
/* A bounty (bounty_pc.c): won (the music goes down); then, before the fanfare, the coins falling: battle_seq_end.c
 * asks each frame, 1 while they do (0 at once when nothing was won). They are Mario's from the first one's fall. */
void portBountyWon(struct BattleWork* wp, int coins);
int portBountyShower(struct BattleWork* wp);
void portBountyFrame(void);
int portBountyFrames(void); /* how long its coins have fallen, 0 none do (flows_pc.c: tests) */
struct BattleGroupSetup;
/* battle_database_jon.c: a Pit battle's name (its symbol's), NULL for any other */
#ifndef PORT_REL_NAME /* (outside the REL its name is the linked one: tools/port/rel_rename.py) */
#define portJonGroupName rel_jon__portJonGroupName
#endif
const char* portJonGroupName(const struct BattleGroupSetup* group);
/* evt_sub.c evt_sub_get_coin (a Trouble's reward): the coins paid ("rules_trouble_coins": 20 becomes 30). */
int portRulesTroubleCoins(int coins);

/* --- The remake's enemy rules --- */
/* battle_event_cmd.c btlevtcmd_GetExp ("rules_bomb_no_sp"): the Star Points
 * a defeated unit gives. */
int portRulesExp(struct BattleUnit* unit, int exp);
/* battle_damage.c ("rules_buzzy_blast"): a part's defense attribute for the
 * element (2: immune). */
int portRulesDefenseAttr(struct BattleUnit* target, int element, int attr);
/* battle_detect.c BattleSamplingEnemy ("rules_flower_fuzzy"): the target
 * list built, trimmed. */
struct BattleWorkWeaponTargets;
void portRulesTargets(struct BattleWorkWeaponTargets* d);
/* battle_unit.c, a unit leaving holding what it stole ("rules_bandit_returns"):
 * TRUE when it went back to Mario (the field NPC keeps nothing). */
int portRulesStolenBack(struct BattleUnit* unit);
/* npcdrv.c _npcHitCheckSphere ("rules_spider_strike"): the reach of a hit
 * on this field NPC. */
struct NpcEntry;
float portRulesFirstStrikeReach(struct NpcEntry* npc, float r);

/* Unit scripts (jon/las/tst unit_basabasa_chururu.c, "rules_swoopula_swoop"):
 * args the bite's weapon and an out value: 0, or half the time a weapon for
 * the remake's Swoop (the bite's power, no piercing, no drain). */
struct EventEntry;
int portEvtRuleSwoop(struct EventEntry* event, int isFirstCall);
/* Unit scripts (gor unit_boss_kanbu1.c, the prologue's Lord Crump): arg an out value, 1 when Goombella's
 * first-battle lines in his fight are done with: the file is past that fight (the story never shows them again),
 * or a mode fights him (a refight, a boss rush step; port/include/port/mode_lending.h). Not a setting. */
int portEvtCrumpTutorialDone(struct EventEntry* event, int isFirstCall);
/* Unit scripts (jon/las/tst unit_wanwan.c, "rules_chomp_still"): args the
 * unit and an out value, 1 while Mario's side aims a jump at it (it holds
 * still instead of hopping). */
int portEvtRuleChompHold(struct EventEntry* event, int isFirstCall);

/* --- Bosses --- */
/* battle_monosiri.c ("rules_retattle"): TRUE when this kind's HP shows only
 * once tattled in this battle (a boss's second fight). */
int portRulesRetattle(int kind);

/* --- Players' wishes --- */
/* battle_damage.c ("balanced_badges"): how many of a Power Rush / Mega Rush
 * count. */
int portRulesBadgeStack(int count);
/* battle_damage.c ("balanced_badges"): a Charge's strength as it applies. */
int portRulesChargeCap(int strength);
/* sac_muki.c ("balanced_badges"): Power Lift's gauge cap. */
float portRulesPowerLiftMax(float max);
/* battle_event_cmd.c btlevtcmd_WeaponAftereffect ("no_stage_hazards"). */
int portRulesNoStageHazards(void);
/* battle_audience.c BattleAudienceItemOn ("no_audience_throws"). */
int portRulesNoAudienceThrows(void);
/* battle_audience.c BattleAudience_CheckReactionPerPhase: 1 when phase reaction `reaction` (4 the Boo, 9 the
   Shy Guy's run) is left out (a shared online battle: the crowd's acts on the battle are off, as its throws) */
int portRulesNoAudienceStageActs(int reaction);
/* battle_camera.c, evt_cam.c ("less_shake"): a shake's size. */
float portRulesShakeScale(void);
/* mario_motion.c marioFall, peach_parasol_pc.c ("spring_jump_standing"): the Ultra Boots' Spring Jump
 * starts only from standing, never straight out of a landing. */
int portRulesSpringStanding(void);
/* marioFall: a landing that would go into the Spring Jump may (logged with TTYD_JUMP_LOG=1). */
int portRulesSpringLanding(void);
/* marioBoots, mot_stay: a Spin Jump or Spring Jump started, logged with TTYD_JUMP_LOG=1 (tests). */
void portRulesJumpLog(const char* what);

/* battle_seq_command.c BattleCommandInput ("rules_audience_pause"): drops
 * this frame's presses while something the audience threw is in the air. */
void portRulesCommandInputPre(void);
/* battle_seq.c btlseqMove ("rules_sp_fill_wait"): TRUE while Star Power
 * sparkles still fly to the gauge (the enemy phase waits). */
int portRulesWaitStarPower(void);

/* battle_event_default.c _get_escape_rate: the Run Away gauge's start (higher is easier; 100 full), given the
 * enemy group's. "rules_doopliss": full in the Doopliss fight he can't be hurt in.
 * "rules_run_streak": less for each battle run from in a row (GSWF PORT_GSWF_RUN_STREAK_*), 100 stays. */
int portRulesEscapeRate(int rate);
/* battle_event_default.c, a try to run away over (away 1: it worked): the streak counted ("rules_run_streak") */
void portRulesRanAway(int away);
/* gra_00.c, the Twilight Trail shed scene ("rules_doopliss_shed"): Doopliss's
 * surprise attack takes 1 HP from Mario (never his last); the out value is 1
 * when it did (the script plays Mario's hurt pose). */
int portEvtRuleShedHit(struct EventEntry* event, int isFirstCall);
/* rels/jin unit_faker_mario.c ("rules_doopliss"): arg 1 set to 1 when Doopliss, beaten, gets up again (arg 0: Vivian has
 * joined Mario) */
int portEvtRuleDooplissUp(struct EventEntry* event, int isFirstCall);

/* --- The Glitz Pit ("rules_glitz_conditions"; tou.c, battle_seq.c) --- */
/* tou.c evt_tou_get_rule_info, given its mode (the opponent's id) and whether
 * it is after chapter 3 and Mario in the minor league: TRUE with the remake's condition (the speech's
 * message tag, the rule id and its two parameters) for Rawk Hawk (none) and
 * the Armored Harriers, the Iron Adonises (in the minor league only: a partner's FP move at least once). */
int portRulesGlitzRule(int mode, int after, int minor, const char** speech, int* id, int* param, int* param2);
/* tou.c evt_tou_get_rule_info, the draw among a table's n condition ids (-1: one not to be drawn) with the game's
 * draw(): the place drawn, none of the last ones again soon (GSWF PORT_GSWF_GLITZ_RULES_*) and none the player can't
 * meet or can't break; -1: the game's own draw */
int portRulesGlitzDraw(const int* ids, int n, int (*draw)(void));
/* tou.c fight_money ("rules_glitz_pay"): the coins for a match against opponent (a fighter's id), given the game's; and
 * the script's line about the part that is for the condition (arg an out value: the text, 0 when there is none) */
int portRulesGlitzPay(int opponent, int won, int pay);
int portEvtRuleGlitzBonus(struct EventEntry* event, int isFirstCall);
/* tou.c evt_tou_get_rule_msg2 and battle_seq.c's condition banner: the short
 * text's message tag for a rule id only the remake's conditions use, or NULL. */
const char* portRulesGlitzDesc(int id);
/* tou.c evt_eat_cake: arg 0 before the cake heals (keeps the Star Power), 1
 * after (puts it back): the first cake gives no Star Power. */
int portEvtRuleCakeSp(struct EventEntry* event, int isFirstCall);
/* msgdrv.c msgSearch: these rules' own messages (pc_rules_*), or NULL. */
const char* portRulesMsg(const char* tag);

/* --- The stagehand ("rules_tremor_stagehand") --- */
/* battle_seq.c btlseqMove, each phase's start: TRUE while a stagehand still
 * carries a partner (the phase waits). */
int portRulesStagehandWait(int phase);

/* --- Auto-win much weaker fights ("auto_win_weak") --- */
/* npcdrv.c fbatEncountCheck: Mario touched or struck this field enemy. */
void portRulesFieldTouch(struct NpcEntry* npc);
/* npcdrv.c fbatBattleMode: TRUE when the touched enemy's group is far below
 * Mario's level and the fight is won at once (the coins and drops set as a
 * won battle's, result 1). */
struct FieldBattleInfo;
int portRulesAutoWin(struct NpcEntry* npc, struct FieldBattleInfo* info);

/* --- Story mode ("story_mode", Accessibility) ---
 * For players here for the story. 1: every battle plays itself (Mario's and
 * the partner's commands chosen by the versus computer, port/src/aurora/
 * story_mode_aurora.c; action commands and guards automatic: portGameplus
 * answers "ac_attack_assist" and "ac_guard_assist" 2 meanwhile). 2: that, and
 * an ordinary field fight (no boss, no scripted fight) is won at once as
 * Auto-win weak fights does, with the Star Points the fight would give,
 * unless they would level Mario up (that fight plays itself, so the level-up
 * comes as ever). Off online, in the Pit, Master Quest and the challenges
 * that test battles; under Console-accurate's lock-out. The mode now, 0 off. */
int portStoryMode(void);
/* a battle playing itself now (story mode on, in a battle, not versus) */
int portStoryModeBattle(void);
/* port/mods/mods.cpp, at start (Aurora): the battle command menu's hooks that play it */
void portStoryModeRegister(void);

/* the flash effects' draws (eff_akari_sflush_n64.c, eff_wangflush_n64.c,
 * eff_toge_flush.c, eff_hagetaka_flush_n64.c, eff_thunder_n64.c;
 * "less_flashing"): a flash's alpha, toned down. And fadedrv.c's: a short
 * fade in from a bright colour (a scripted flash: lightning, a laser, a Special's burst). */
int portRulesFlashAlpha(int alpha);

/* --- Battle screen information (output only) --- */
/* battle_seq_command.c ("battle_sp_grey"): TRUE when no Special obtained is
 * affordable now (the Special command is greyed). */
int portRulesSpecialsShort(void);
/* ac_cue_pc.c, each frame a timed press is predicted ("spring_jump_cue"):
 * the unit, the kind (1 attack, 2 guard), frames to the judgement, the
 * window's width. */
void portRulesAcWindow(void* unit, int kind, int toJudge, int window);

/* --- Tests: each rule's decision as it is made ($TTYD_RULE_TRACE=1) ---
 * "[rule] KEY on: WHAT" where the rule changed what the game does, "[rule] KEY off: WHAT" where the game went
 * its own way at the same place, the first 4 of each key and state (tools/port/gen_gameplay_matrix.py turns a
 * rule on or off from its Start-menu row and asserts the line). Nothing without the variable. */
void portRuleTrace(const char* key, int isOn, const char* fmt, ...);
/* the trace held (1) while a sum is only looked at, the Damage preview's: its lines are the hit's; 0 lets it go */
void portRuleTraceHold(int hold);
/* $TTYD_RULE_TRACE=1: an off rule's check that costs something is made only for its trace line then */
int portRuleTracing(void);

#ifdef __cplusplus
}
#endif

#endif
