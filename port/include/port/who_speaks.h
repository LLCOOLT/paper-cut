#ifndef PORT_WHO_SPEAKS_H
#define PORT_WHO_SPEAKS_H

/* Who's speaking ("who_speaks", Accessibility > Hearing and reading; Off, Names, Names and colours; Experimental;
 * port/src/common/who_speaks_pc.c, the row: port/settings/features/battle_aids.cpp): a small name tag on the top
 * edge of each speech balloon, with the name of who says it: Mario (or the one played as), the partner, a battle's
 * speaker by the game's own name for it, and the story's people by their kind or name, read from their model
 * (Toad, Goomba, Pianta, Professor Frankly...). A speaker it can't name gets no tag. With colours, each speaker's
 * tag has a colour of its own (the same every time). Only what the player knows: someone the story hasn't named yet
 * (Doopliss before his name is guessed, Goombella, Lord Crump, Koops, the Shadow Sirens, Gloomtail before their
 * naming lines) is the game's own "?????" in each language, and Doopliss in Mario's body is "Mario". The base
 * game's people with names of their own (Podley, Don Pianta, the Punies, the Glitz Pit's fighters, the Excess Express's
 * passengers...: port/include/port/who_speaks_people.h) are named once a line has named them, kept in the save, and
 * until then go by their kind (a Goomba, a Toad) or "?????". Own names ("who_speaks_names", in the panel:
 * port/settings/features/who_speaks_names.cpp; Once met, the default, or From the start) gives everyone the game names
 * that name from their first line instead (Doopliss, Ms. Mowz, Bobbery, Goombella... and Doopliss's "?????" in his
 * first fight). Name tag
 * ("who_speaks_tag", in Who's speaking's panel: port/settings/features/who_speaks_tag.cpp) picks the balloon's corner
 * (top left, the default, top right, bottom left, bottom right); the tag steps aside from the balloon's tail.
 *
 * Tests: "[speaker] <name> (<model or source>)" once per new speaker or source; "[speaker] tag at the <corner>" once
 * per corner used; "[speaker] own names once met|from the start" when Own names is read changed. */

#ifdef __cplusplus
extern "C" {
#endif

struct WindowEntry;

/* msgdrv.c msgWindow_Disp, after the window and its text are drawn: the tag over it */
void portWhoSpeaksDraw(struct WindowEntry* window);
/* a field NPC's name by its model, as its tag would name it (game encoding), or NULL where none is known; for
 * Find your way by sound's "Where am I?" (port/include/port/sound_guide.h) */
/* a speech balloon is up now (a talk's, a boss's, the Shadow Sirens'): what shows at the top of the screen on its own
 * (the ready notice) waits for the talk to end instead of opening half under the balloon */
int portSpeechBalloonUp(void);
struct NpcEntry;
const char* portWhoSpeaksNpcName(struct NpcEntry* npc);
/* Paper Cut's own NPCs (named "pc_...") drawn as someone their model isn't (a Paper Mario 64 partner or boss on a
 * Toad's model, another game's boss): a namer, added once by the module that spawns them, gives the name their tag
 * shows for the NPC named npcName, in the game's encoding: NULL not one of its NPCs, "" no tag. Asked each time
 * a balloon shows (so a language or link change is seen). Those named pc_pm64_, pc_spmb_ or pc_ssb_ that no namer
 * names get no tag, never the Toad underneath. */
typedef const char* (*PortWhoSpeaksNamer)(const char* npcName);
void portWhoSpeaksAddNamer(PortWhoSpeaksNamer namer);

#ifdef __cplusplus
}
#endif

#endif
