#ifndef PORT_LUIGI_CHALLENGE_H
#define PORT_LUIGI_CHALLENGE_H

/* Luigi's challenge, known from Paper Mario 64 mods (port/src/common/luigi_challenge_pc.c; its row is in the Rule
 * sets' panel, Settings > Adventure > Challenges, luigi_challenge.cpp): Mario never levels up; in return every badge
 * costs 1 BP (one that costs 0 stays 0) and he starts with more BP. It doesn't change who is played.
 *
 *   challenge_luigi     the rule (off by default)
 *   challenge_luigi_bp  the BP it starts with, a step of portLuigiChallengeStep (16 by default)
 *
 * No level-ups: portRunRulesNoLevels (port/run_rules.h) is on with it.
 * The costs: held in the item table itself, the one place every screen, shop, loadout and check reads. Each real cost
 * is kept and put back when the rule goes. What needs the real cost (a price made from it, a quiz) asks
 * portBadgeRealCost; code that reads or writes the table's costs for keeps lifts the rule first.
 * The BP: raised to the start value once, when the rule is first seen on for a file (never lowered); what was added is
 * the file's own record (save words PORT_GSW_LUIGI_CHALLENGE_*) and is taken back when the rule is turned off. */

#ifdef __cplusplus
extern "C" {
#endif

/* the badges cost 1 BP now */
int portLuigiChallengeCosts(void);
/* a cost as it is worn now: 1 at most while the rule holds */
int portLuigiChallengeCost(int cost);
/* an entry of the port's own filled in: its cost, held at 1 while the rule holds */
void portLuigiChallengeSetCost(int id, int cost);
/* the item's cost without the rule */
int portBadgeRealCost(int id);
/* the item table's costs as they are without the rule, until the next frame */
void portLuigiChallengeLiftCosts(void);
/* the BP added to the file taken back, until the next frame: before code sets a new file's stats */
void portLuigiChallengeLiftBp(void);
/* the file's BP was replaced whole (the practice jump): its record starts over, and with the rule on so does its BP */
void portLuigiChallengeForget(void);
/* the BP the challenge added to a file, from its save words (0 none) */
int portLuigiChallengeAdded(const unsigned char* gsw);
/* a file's own BP: bp (its most BP) without what the challenge added to it, by its save words */
int portLuigiChallengeRealBp(int bp, const unsigned char* gsw);
/* this file's own BP is real now (another game's, each their own game online). A file on the challenge has its start
   value still, and its record says what of it is the challenge's */
void portLuigiChallengeTakeBp(int real);
/* the BP of a step of challenge_luigi_bp; 0 past the last */
int portLuigiChallengeStep(int step);
/* the starting BP chosen while the rule holds, else 0 (co-op's players with stats of their own have it at least) */
int portLuigiChallengeStart(void);
/* the frame (portRunRulesFrame): the costs, in every sequence; then the file's BP, in the field with no menu up */
void portLuigiChallengeCostsFrame(void);
void portLuigiChallengeFileFrame(void);

#ifdef __cplusplus
}
#endif

#endif
