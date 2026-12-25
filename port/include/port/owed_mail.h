#ifndef PORT_OWED_MAIL_H
#define PORT_OWED_MAIL_H

/* Peach's mails owed on the way back (port/src/common/owed_mail_pc.c).
 *
 * After chapters 1 to 6, Peach's mail comes as Mario walks through one room on his way back to Rogueport (hei_01,
 * win_01, gor_03, tik_07, gor_00, gor_04: each room's own peach_mail, spawned by its init at the story value before
 * the mail), and the pedestal by the Thousand-Year Door takes the Crystal Star only at the value the mail sets
 * (tik_05.c's init). A way back that misses that room (a trip, a pipe, a mode's way home) left the story there with
 * no sign: the pedestal glowed and did nothing. So while the story waits on a mail, coming into any room of
 * Rogueport or its sewers other than the mail's own (and the rooms the walk comes through before it) plays the mail
 * there: the jingle, the mail read, and the story value it gives, before the room's init reads the story (so the
 * pedestal takes the star the same visit). Not in the open world (its own gates) or a special place's visit.
 *
 * Plain C, every build. */

#ifdef __cplusplus
extern "C" {
#endif

struct EventEntry;

/* evt_bero_get_info, every room's init (src/event/evt_bero.c): the owed mail, if one waits */
void portOwedMailRoom(struct EventEntry* event);
/* src/driver/seqdrv.c, a map change into a room of the story's world: chapter 7's end owed (TEC's farewell in
 * aji_17, the hideout's explosion by moo_04, Professor Frankly's lines by the teleporter house's door): the way goes
 * to the scene, or the story is set as the scene leaves it */
void portOwedMapChange(const char** map, const char** bero);

#ifdef __cplusplus
}
#endif

#endif
