#ifndef PORT_WHO_SPEAKS_PEOPLE_H
#define PORT_WHO_SPEAKS_PEOPLE_H

/* Who's speaking's named people (port/src/common/who_speaks_people_pc.c, for who_speaks_pc.c): the base game's
 * people with names of their own who speak in the field (Podley, Don Pianta, the Punies, the Glitz Pit's fighters,
 * the Excess Express's passengers...), each by their model and, where a model is several people's, the map's name
 * for the NPC and the map. Their names are the game's own text in each of its languages (the Trouble Center's client
 * names, Goombella's Tattle of them, a battle unit's name). A name shows once the game has said it: any line the
 * player is shown that has it (in the game's text language), kept in the save (PORT_GSWF_WHO_NAMES), or, for the
 * story's people, once the story is past the scene that names them. Plain C, every build. */

#ifdef __cplusplus
extern "C" {
#endif

/* The person an NPC is: npcName the map's name for it (game encoding, NULL none), models its model names
 * (who_speaks_pc.c's npcModels), lang the game's text language (0 English, 1 German, 2 French, 3 Spanish, 4 Italian,
 * 5 Japanese, -1 the player's own translation). Returns their name (game encoding) and sets *known (heard yet), or
 * NULL: not one of them (*matched 0), or one this language gives no name (*matched 1). en: their English name, the
 * log's (NULL where matched is 0). */
const char* portWhoPerson(const char* npcName, const char* const models[3], int lang, int* matched, int* known,
                          const char** en);
/* A line shown (its whole text, game encoding): the people it names are heard from now on, on this file. */
void portWhoPeopleHeard(const char* text, int lang);

#ifdef __cplusplus
}
#endif

#endif
