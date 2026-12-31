/* Online play, "sync what matters" (docs/STATE_SYNC.md). Each player runs
 * their own game and the games exchange chosen state: where each player is, the
 * story, the pouch, the room's enemies and objects. Nothing must stay identical,
 * nothing restarts, and the players can be in different rooms. Up to four, by
 * address (the host the hub: guests' messages pass through it) or in a relay
 * room. A battle the players in a room share (up to four) runs in every game,
 * the one who started it deciding and each player choosing on their own screen.
 *
 * Players start it from the Start menu's Online tab (pause_online_aurora.c):
 * Host a room / Join by code (the relay's rooms) or by address; or from the
 * launcher's Online tab, before the game (portStateSyncLaunch), or an invite
 * link. Tests start it from the environment, with one of:
 *   TTYD_SYNC_HOST=<port>           listen there (player 1; up to three guests)
 *   TTYD_SYNC_JOIN=<address>:<port> join (players 2-4): [::1]:47800, 127.0.0.1:47800
 *   TTYD_SYNC_HOST_ROOM=<code|new>  host a room on the relay (two players)
 *   TTYD_SYNC_JOIN_ROOM=<code>      join it
 * Optional: TTYD_SYNC_AT=<frames> connects only after that many game frames
 * (mid-game joins in tests), TTYD_SYNC_LOG=<n> a status line every n frames
 * (default 60), TTYD_NET_FAULTS (port/online_faults.h). */
#ifndef PORT_STATESYNC_H
#define PORT_STATESYNC_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Playing together (co-op, statesync_coop_pc.inc; docs/STATE_SYNC.md "Playing together"): every linked
 * story session is one adventure in the host's world. The host's game is the world: each guest's game
 * follows it (the same room, Mario where the host's is, the host's story, items and NPCs; the guest's
 * own save is never written), and each guest plays a character of the host's party from their own
 * controller, which goes to the host's game as that player's (players 2-4 there, as on one computer):
 * seat 2 the partner (Luigi with Brothers mode on), seats 3 and 4 the follower or a companion. In a
 * shared battle each plays that character's turns. Watchers watch; the party modes (versus, the raid,
 * the quiz, card duels) run as before. */
#define PORT_STATESYNC_LOBBY 1
int portStateSyncCoopOn(void); /* 1: linked in a co-op story session now (no party mode running) */
/* a player's part (player 1..4): 0 none or not here, 1 Mario, 2 the partner, 3 Luigi (Brothers mode),
   4 a follower or companion, 5 watching */
enum { PORT_COOP_PART_NONE, PORT_COOP_PART_MARIO, PORT_COOP_PART_PARTNER, PORT_COOP_PART_LUIGI, PORT_COOP_PART_COMPANION, PORT_COOP_PART_WATCH };
int portStateSyncCoopPart(int player);
/* 0.7.1 changed how some Remake rules play (Power Bounce, waking a sleeper, the pipe room...), and 0.7.0 plays online
 * with it: 0 while a linked game is 0.7.0 (every game then plays them as 0.7.0 does), else the base of the Star Power
 * Appeal gives under Remake balance, the host's (25 the game's, or what the host's linked remake says), so never 0.
 * The host tells its guests with its settings (the line PORT_RULES071_KEY). Not online: this game's own.
 * $TTYD_RULES071=0 (tests): as with a 0.7.0 friend. */
#define PORT_RULES071_KEY "rules071_appeal"
int portStateSyncRules071(void);
/* a number a rule reads from the linked remake (key: its line in the host's settings; own: what this game's says, 0
 * none): online the host's for everyone, 0 with a 0.7.0 friend */
int portStateSyncRuleValue(const char* key, int own);
int portStateSyncMe(void); /* this game's player number (1 the host, 2-4 a guest; 0 before the host says) */
/* co-op pings (ping_pc.c): this game's ping for seat (1-4) at (qx, qz) in ping steps, to everyone in its room
   (SS_R_PING, through the host); 0: not playing together online now (the ping goes in the pad, as offline) */
int portStateSyncPingSend(int seat, int qx, int qz);
/* this game follows the host's world as a co-op guest now (its own Mario hidden, its keys off) */
int portStateSyncCoopGuest(void);
/* a co-op guest: the host's partner, by the host's newest word: 1 out, 0 walking unseen (Brothers mode's Luigi in
   its place, brothers.h portBrothersPartnerUnseen), -1 no word of it (not a guest, no word yet, none out, a battle) */
int portStateSyncCoopHostPartnerOut(void);
int ssWorldMirrorHeld(void); /* a co-op guest whose game holds the host's world (protocol 6's mirror) */
/* House doors (evt_door.c): the door this game's room shows from inside now (its names' hash, the same in every
   game; 0 none), which the host says with its place (PlayerMsg.door); and a co-op guest's game shown with that door
   inside, or none, as the host's is: 0 already so, 1 a change under way, 2 going in, 3 going out, -1 not one this
   room has set up (yet) */
uint32_t portStateSyncDoorInside(void);
/* that door's place in the room's own data (port/rel_pc.h portRelDataOffset; its size in *relSize), 0 none: a guest's
   game finds it there when none of its own scripts has reached it (a scene only the host's game played set it up) */
uint32_t portStateSyncDoorWhere(uint32_t* relSize);
/* (the host's door, its map, and its place there; 4 too: the inside shown again, a script of this game's own hid it;
   -2: a showing that never ended, stopped, to be shown again) */
int portStateSyncDoorShow(uint32_t door, const char* map, uint32_t at, uint32_t relSize);
void portStateSyncDoorRoom(void);          /* a room loading (mapLoad): its doors known anew, none shown inside */
/* the host's game, with co-op guests playing: their controllers are players 2-4's (second_player_pc.c) */
int portStateSyncCoopHost(void);
/* the host's game: seat s's (2-4) player has a controller here now (an online guest's) */
int portStateSyncCoopPadHere(int seat);
/* the host's game: seat s (2-4; 0 any of them) is a linked guest's, its controller fresh or not (a guest a
   step behind, loading a room or held in one long frame, still plays: only the link's end frees the seat,
   so no "left" and nothing of theirs taken away meanwhile) */
int portStateSyncCoopSeatTaken(int seat);
/* A co-op guest playing Mario (seat 1): its Start is Mario's Start menu, the big one. MenuOk (the guest's
   game, win_main.c): it may open now (the host's Mario is free). MenuHeld (the host's game): the host's world
   stands still while that menu is up ("Paused by <guest>" on every screen). ItemUsed and PartnerPicked (the
   guest's menu, win_main.c): the item's HP, FP and SP and the partner switch done in the host's game too,
   whose pouch and party are the shared ones (the item itself leaves through the pouch's own changes). */
int portStateSyncCoopMarioMenuOk(void);
int portStateSyncCoopMarioMenuHeld(void);
/* A guest joined with its Start menu up: the menu closes itself through its own close (win_root.c: the
   Online page's Close, B at the tabs), and the game follows the host's from there (statesync_pc.c) */
int portStateSyncMenuCloseWanted(void);
void portStateSyncCoopItemUsed(int item, int target);
void portStateSyncCoopPartnerPicked(int partner);
void portStateSyncCoopBadgeWorn(int badge, int on); /* win_badge.c: worn (1) or taken off (0) from Mario's menu */
/* tests (input_pc.c's wait_peer): another game in the session shows what: "card" (its player's card open),
   "paused" (the host's world held by a Start menu); "!" before either: not */
int portStateSyncPeerShows(const char* what);
/* tests (input_pc.c's "online last_pause"): this game's pauses from now on are marked its last (a bit of
   PlayerMsg.paused, set only while paused): a guest's "wait_peer paused_last" waits for that one alone, never
   counting pauses it may have missed while away) */
void portStateSyncMarkLastPause(void);
void portStateSyncTestPause(int on); /* a test's: this game reads as paused to the others (online hold_pause) */
/* The host's pick for everyone (the Online screen's lobby): pick 1 the adventure, 10-16 the party games;
   a, b its arguments. Set: the host only (to every guest, and to a guest joining later). Get: 0 none,
   *version +1 per new pick. A Bingo with PORT_PICK_LATE in its b began before this player came: its card alone, the
   room's pick stays what it was. */
#define PORT_PICK_LATE 0x100
void portStateSyncPickSet(int pick, int a, int b);
int portStateSyncPick(int* a, int* b, unsigned* version);
/* Seats: 1 Mario (the host's, or a guest's who took it: their controller is then the host's game's
   controller 1, and the host plays the seat the guest had), 2 the partner (Luigi with Brothers mode on), 3 and 4 a companion
   each. SeatPlayer: who sits there (0 nobody). Ask: this player asks for that seat (its holder is asked;
   an empty one is taken); Asked: 1 while a request waits for this player's answer; Answer: yes or no;
   Set: the host, at once; Pending: 1 while an agreed change waits for a calm moment (the field, no
   scene or battle). */
int portStateSyncSeatPlayer(int seat);
/* playing together, a guest's or a watcher's game: the Play as pick (PORT_PLAY_AS_*, port/luigi.h) the shared
   world's hero is drawn as, the host's (its player messages say it), whoever sits in Mario's seat: a swap of
   seats changes who walks the hero, not who the hero is. -1 when it's this game's own (the host's game) or not
   heard yet. The status bar's face (luigi_faces_aurora.c), the cards' and the strip's name and face
   (player_menu_pc.c) and Who's who go by it, so they show the character on the screen */
int portStateSyncHeroPlayAs(void);
void portStateSyncSeatAsk(int seat);
int portStateSyncSeatAsked(int* fromPlayer, int* seat);
void portStateSyncSeatAnswer(int yes);
void portStateSyncSeatSet(int seat, int player);
int portStateSyncSeatPending(void);
/* a player's seat (1-4) while playing together, 0 none (a shared battle's characters go by it): its own
   controller's, not its second controller's */
int portStateSyncSeatOf(int player);
/* seat (2-4) is its player's second controller's: a guest with two controllers plays two seats (SeatPlayer is
   that guest for both); its card isn't mirrored, its character is the host's game's to walk */
int portStateSyncSeatSub(int seat);
/* the host: seats a and b's players swapped at the next calm moment (each with its controller, a second
   controller's too); 0 and *why when it can't be (Mario's seat never a second controller's or nobody's) */
int portStateSyncSeatSwap(int a, int b, const char** why);
/* a co-op guest: seat (2-4)'s character in the host's game (port/player_menu.h's portCoopCharacterOf there:
   -1 Luigi, 0 nobody, else a party member) and its Paper Mario 64 look (pm64, may be NULL);
   PORT_STATESYNC_NO_CHARACTER when this game isn't a co-op guest or the host's haven't come yet */
#define PORT_STATESYNC_NO_CHARACTER (-100)
int portStateSyncSeatCharacter(int seat, int* pm64);
/* the same for any game that follows the host's world, a watcher's too (the seats and their characters come to
   it as to a guest): who plays which character on this screen (the Wardrobe colours shown, port/cosmetics.h) */
int portStateSyncWorldSeatCharacter(int seat);
/* a co-op guest: the Paper Mario 64 look the host's game has on TTYD partner party (1-7) in *p (0 its own
   look), 1 if known (else this game's own, 0) */
int portStateSyncCoopHostWorn(int party, int* p);
/* a co-op guest: who is with Mario in the host's mode, worn or put away (portMembersLentWith), 0 not told or none lent */
unsigned portStateSyncCoopHostLentWith(void);
/* Team bonus (the host's setting team_bonus, on unless it's 0): in a shared battle, a turn of the players'
   side where everyone who acted landed their action command Nice or better gives a quarter bar of Star
   Power, in the host's world (every game takes it from the battle's own snapshot). +1 each time one was
   given, in every game (the "Team bonus!" pop-up). */
unsigned portStateSyncTeamBonusCount(void);
/* The guest's copy of the host's adventure (coop_save_pc.c): kept in <user>/coop/ as the host's game
   saves, changes rooms and every few minutes, written whole each time (a crash never leaves half a copy).
   Pending: 1 when a copy wasn't taken yet (never while playing together), with the host's name and its
   slot image (PORT_CARD_SLOT_SIZE bytes, a GameCube image; image may be NULL); Done: it's taken (or
   declined for good). Write: a guest's game, the copy that came. */
int portCoopCopyPending(char* hostName, size_t cap, uint8_t* image);
void portCoopCopyDone(void);
int portCoopCopyWrite(const char* hostName, const char* room, const uint8_t* image, size_t n);
/* ...of the room's session (its host's id, 0 not known). hosting: this game hosts the room on, or makes the copy from its
   own world; played: with play of this player's own in it. Such a copy is never written over by another session's save or
   an older one: it goes aside under a name of its own. Apart: the next save has none of that play in it. */
int portCoopCopyWriteAs(const char* hostName, const char* room, const uint8_t* image, size_t n, uint64_t session,
                        int hosting, int played);
void portCoopCopyApart(void);
/* every copy kept (the Save files page's Co-op copies), newest first: its file's name in <user>/coop, the
   host's name and the room as the file's name has them (made file-safe), when it was last written (seconds
   since 1970), taken (put into a file already, or declined). Read: its slot image (a name from the list);
   MarkTaken: not offered again; Delete: gone for good. */
typedef struct PortCoopCopyInfo {
    char file[128];
    char host[48];
    char room[24];
    long long mtime;
    int taken;
    int mine; /* this player hosted on in it */
} PortCoopCopyInfo;
int portCoopCopyList(PortCoopCopyInfo* out, int max);
int portCoopCopyRead(const char* file, uint8_t* image);
void portCoopCopyMarkTaken(const char* file);
int portCoopCopyDelete(const char* file);
/* The copy's name without ".sav" (<host>_<room>): the guest's achievements are kept under it
   (achievements_pc.c); and the name of the copy offered now (0: none). */
void portCoopCopyKey(const char* hostName, const char* room, char* out, size_t cap);
int portCoopCopyPendingKey(char* out, size_t cap);
/* Hardcore and leaderboard runs are single-player: such a file neither hosts nor joins (why, English) */
const char* portStateSyncSoloOnly(void);

/* ---- the room's people (online_end_pc.c, pause_online_aurora.c; docs/STATE_SYNC.md "Leaving and coming
   back") ----
   Platform: a player's computer (PORT_SYNC_OS_*, 0 not known); Quality: their link (the host's to a guest,
   a guest's to the host: 0 not known, 1 good, 2 fair, 3 poor, from the round trip). Remove: the host only:
   that player is told and goes back to their own adventure; their game can't come in again this session. */
enum { PORT_SYNC_OS_NONE, PORT_SYNC_OS_WINDOWS, PORT_SYNC_OS_MAC, PORT_SYNC_OS_LINUX, PORT_SYNC_OS_IOS,
       PORT_SYNC_OS_ANDROID, PORT_SYNC_OS_WEB };
int portStateSyncPlayerPlatform(int player);
int portStateSyncPlayerQuality(int player);
int portStateSyncPlayerRtt(int player); /* ms, -1 not known */
int portStateSyncRemove(int player);    /* 1 told */
/* the rule settings the host plays this session on that differ from this player's own (a guest's; display,
   sound and controls never): how many; At: the i-th's key, this player's own value and the host's */
int portStateSyncRuleDiffs(void);
const char* portStateSyncRuleDiffAt(int i, int* own, int* host);
/* a co-op guest's game may not keep the world it has as a save of its own now (quick resume, autosave):
   it's the host's (playing together, or just after, until the player chose where to go) */
int portStateSyncCopyHeld(void);
/* ... but it's this player's to keep, as a co-op copy: the room was taken over here, and this game hosts it (or did, the
   session over). What Mario is given there stays with that copy; as a guest it goes with the host's next word */
int portStateSyncCopyKept(void);
/* camdrv.c's cutscene bars and statuswindow.c's HUD: 1 when this screen shows a scene now (Mario's keys
   off; a co-op guest's or a watcher's: the host's, as theirs are off all session) */
int portStateSyncSceneShown(void);
/* a co-op guest's own copy of a host-driven box waiting for A (an item's "You got" box, a text box of its own
   copy of a scene, the mail's): 1 when it presses on by itself, the host's game free again (its own read there;
   `what` names it for the log). Never in a game that isn't a co-op guest (statesync_resync_pc.inc) */
int portStateSyncGuestPressOn(const char* what);
/* Try again after a failure (the last Host or Join, as it was asked); 0 none to try */
int portStateSyncRetry(void);
/* A phone's app and online play (docs/STATE_SYNC.md "Leaving and coming back"): the system's lifecycle
 * (android_pc.c, ios_app.m). AWAY, the app about to go to the background: the others are told this player
 * stepped away (their place, seat and link kept up to 10 minutes; a shared battle plays their units at once),
 * sent before the app is held; SUSPEND, it's in the background where the system takes its sockets (iOS): its
 * connections closed cleanly, its place kept; BACK, in front again: connected again at once, the others told. */
enum { PORT_SYNC_APP_BACK, PORT_SYNC_APP_AWAY, PORT_SYNC_APP_SUSPEND };
void portStateSyncBackground(int state);
/* Each pass of the window's loop (vi_aurora.c), held: 1 while no game frame runs because nothing can be drawn and the app
 * isn't in the background (iPhone and iPad: Control Centre, a system alert, the app switcher): the connection goes on
 * being served, and after a few seconds the others are told that this player stepped away. The room stays here: it goes
 * to a guest only when the app is really put away. Returns 1 in a session (where a computer's window keeps the game
 * running minimised: aurora_set_keep_running) */
int portStateSyncHeld(int held);
/* player 1-4 said they stepped away and hasn't come back (their app in the background) */
int portStateSyncPlayerAway(int player);
/* A session that ended without a Leave (a crash, the system ending a phone's app in the background) is
 * offered again for 15 minutes (<user>/online_resume.txt, online_resume_pc.c): never joined by itself. Offer:
 * 1 with the room's host's name (this player's own when it hosted) and whether this player hosted; Resume: back
 * in that room (the same seat: a host opens the same room, with the same code, its players coming back to
 * theirs); Forget: not offered again. */
int portStateSyncResumeOffer(char* hostName, size_t cap, int* hosted);
int portStateSyncResume(void);
void portStateSyncResumeForget(void);
/* the online service's failure (the relay can't be reached, or dropped for everyone), English */
#define PORT_SYNC_NO_SERVICE "Can't reach the online service. Try again, or play on one computer."

/* Passing the room on (0.6.0, statesync_handoff_pc.inc; docs/STATE_SYNC.md "Passing the room on"): the host of a
 * relay room gives it to a guest playing the adventure with it, at a calm moment (the field, no battle, scene or
 * menu). The host's save as it stands goes to that guest, whose game loads it and takes the relay's host place
 * (the room's code, the host's session and its ticket: the others' games see their host come back, the same
 * session); everyone keeps their seat, and the old host stays in the room as a guest (or leaves: thenLeave).
 * Can: 1 when that player (2-4) can take the room now, else 0 and *why (English); Ask: asked (1), carried out at
 * the next calm moment (a minute at most); Busy: 1 while one is under way (asked, offered, moving). A phone's app
 * going to the background hands its room on by itself when it can (portStateSyncBackground). */
int portStateSyncHandoffCan(int player, const char** why);
int portStateSyncHandoff(int player, int thenLeave, const char** why);
int portStateSyncHandoffBusy(void);
/* 1 while this host's world is held still for a hand-off's offer (Mario's control off, never a scene) */
int portStateSyncHandoffHeld(void);
/* Succession (protocol 6, statesync_handoff_pc.inc; docs/STATE_SYNC.md "When the host leaves"): in a relay room
 * playing together, the host keeps every guest told who comes after it (the guests in player order) and how to
 * take its place (its session id and relay ticket). The host's Leave passes the room on at once to the first of
 * them (LeavePass: to that player, 0 the first; 0 when nobody can take it); LeaveEnd ends the room for everyone.
 * A host that's gone without a word (its game closed, its connection lost) is followed after 15 seconds by the
 * first guest in the order whose own connection is up; the next tries 10 seconds later. The new host's world is
 * its mirror of the old host's (the same revision): nothing is merged. SuccessionCan: 1 when that player (0: any)
 * would take the room if this host left now. */
int portStateSyncSuccessionCan(int player);
int portStateSyncLeavePass(int player);
void portStateSyncLeaveEnd(void);

/* The game's side (statesync_pc.c) */
int portStateSyncOn(void);       /* the mode is on in this game (it may not be connected) */
int portStateSyncLinked(void);   /* connected to the other player now */
int portStateSyncResumeRoom(char* out, size_t size); /* the code of the room offered again (portStateSyncResumeOffer): 0 none */
void portStateSyncGameFrame(void); /* each game frame, from makeKey (system.c) */
void portStateSyncFrameEnd(void);  /* each game frame's end, after every system's update (marioStMain) */
/* Playing together, each guest's own character (docs/STATE_SYNC.md "The guest's own character"):
 * a co-op guest's game walks the character its seat plays itself, from its own controller, and the host's
 * game puts it where the guest's says; the world (enemies, doors, talks, scenes) stays the host's. */
struct PartyEntry;
/* the guest: the seat (2-4) whose character this game walks now, its controller as that seat's
   (second_player_pc.c, brothers_pc.c), 0 none (the host holds it, or not in the field) */
int portStateSyncCoopLocalSeat(void);
/* the host: seat s's character placed where its guest's game has it, this frame (1: its walk is done) */
int portStateSyncCoopPlace(int seat, struct PartyEntry* party);
/* the host moved seat s's character itself (a recall, a fall, back at Mario's side): its guest takes the
   host's place for it */
void portStateSyncCoopSeatMoved(int seat, const char* why);
/* second_player_pc.c: helper h's (0 the partner, 1 player 3's, 2 player 4's) player has taken it, and
   set so (a co-op guest following the host's word) */
int portCoopHelperFree(int h);
/* a helper's character in the air with nothing to land it (second_player_pc.c): down on the floor under it, its
   air flags off; 1 when it was in the air */
struct PartyEntry;
int portCoopHelperLand(struct PartyEntry* party);
void portCoopHelperSet(int h, int free);
/* a co-op guest: helper h's character (1, 2: players 3 and 4's) the host's one here (its party member) */
void portCoopGuestHelperAs(int h, int member);
/* brothers_pc.c: the second player walks Luigi now; set so; Luigi busy with something of his own (a
   hammer swing, tucked away) */
int portBrothersDrivenNow(void);
void portBrothersDrivenSet(int driven);
int portBrothersBusy(void);
struct PartyEntry* portBrothersLuigiAny(void); /* his party entry, drawn or hidden */
/* a co-op guest's own Luigi hit a block from below (its name): the host's game works it
   (portBrothersHitByName, brothers_pc.c) */
void portStateSyncCoopLuigiHit(const char* mobjName);
void portBrothersHitByName(const char* name);
/* The guest's field actions (docs/STATE_SYNC.md "The guest's field actions"): a co-op guest walking its own
 * character plays its actions in its own game at once (Luigi's swing, a talk's start, a block's hit, the
 * partner's move starting, a swap, a pick, an item from Mario's Start menu) and tells the host; the host's game
 * does them for real (hits, talks, abilities, swaps, items, the story) and answers; a refusal takes the
 * guest's back. Its A, B, X, L and R (and picks) go no more as the controller while it walks its character. */
enum {
    PORT_COOP_ACT_HAMMER = 1, /* Luigi's swing (Brothers mode): where and which way */
    PORT_COOP_ACT_TALK,       /* a talk (Luigi's A, a helper's B): name the NPC */
    PORT_COOP_ACT_HIT,        /* a helper's B on a block or switch: name it */
    PORT_COOP_ACT_ABILITY,    /* the partner's field move (X down): a the partner */
    PORT_COOP_ACT_ABILITY_UP, /* X let go */
    PORT_COOP_ACT_SWAP,       /* L or R: a the partner (seat 2) or companion form (3, 4) now, 0 the host's next */
    PORT_COOP_ACT_PICK,       /* the Character strip or wheel: a the strip's entry (port/player_menu.h) */
    PORT_COOP_ACT_ITEM,       /* an item from Mario's Start menu (seat 1): the host's answer to it */
    PORT_COOP_ACT_MENU_PARTNER, /* a partner from Mario's Start menu (seat 1): the host's answer */
    PORT_COOP_ACT_SPIN,         /* Luigi's Spin Dash (Brothers mode, port/include/port/pm64_spin.h): where, which way */
    PORT_COOP_ACT_STRIKE,       /* player 3's or 4's B on an enemy: a first strike (protocol 11): name the enemy */
};
/* the guest: an action of its seat's character, shown here now (at x, y, z facing dir; name: the NPC or block;
   a, b: the kind's numbers; prev: what a refusal puts back, the partner or companion it had). Its number, 0:
   not sent (this game doesn't walk its character now) */
unsigned portStateSyncCoopAct(int kind, const char* name, int a, int prev, float x, float y, float z, float dir);
/* the host: what came of a guest's swing (the block or NPC hit; "" nothing) */
void portStateSyncCoopActResult(int seat, const char* what);
/* second_player_pc.c, the host: helper h's (0-2) guest's actions, done here as its own controller's would be (1:
   done; 0 refused). Swap: member the partner or companion form its game swapped to (0: the next, this game's
   choice). Ability: X down (1) or let go (0) on the partner's field move. */
int portCoopGuestTalk(int h, const char* npc, float x, float y, float z);
int portCoopGuestHit(int h, const char* mobj, float x, float y, float z);
int portCoopGuestSwap(int h, int member);
int portCoopGuestPick(int h, int id);
void portCoopGuestAbility(int down);
/* players 3 and 4 (h 1, 2): a strike at this enemy (1: it waits for the game's field check, a first strike); X on
   their Goombella (member: their companion there), her Tattle (1: begun) */
int portCoopGuestStrike(int h, const char* npc, float x, float y, float z);
int portCoopGuestTattle(int h, int member);
/* players 3 and 4 (h 1, 2), "Moves for all" (port/coop_abilities.h): X on their companion, its partner's own field
 * move (down 1: 1 begun, 0 none now); let go (down 0) */
int portCoopGuestAbilityAt(int h, int down);
/* second_player_pc.c, the guest: a refused action of helper h's taken back (prev: the partner or companion before
   a swap or pick) */
void portCoopGuestActUndo(int h, int kind, int prev);
/* brothers_pc.c: the host, a guest's swing or talk (1 done); the guest, one refused taken back */
int portBrothersGuestSwing(float x, float y, float z, float dir);
int portBrothersGuestTalk(const char* npc, float x, float y, float z);
int portBrothersGuestSpin(float x, float y, float z, float dir);
void portBrothersGuestUndo(int kind);
struct PADStatus;
void portStateSyncApplyPad(struct PADStatus* pads); /* the pad read (DEMOPad.c): a shared battle's pads */
/* a shared battle runs now (each game runs it itself; player 1's game decides, the others follow its
 * steps, and each player's choices come from their own game): co-op's second player is another
 * game's, players 3 and 4 too when they share it (second_player_pc.c) */
int portStateSyncSharedBattle(void);
/* the players in the shared battle under way (2 to 4: controller 1 player 1's, Mario, 2 the
 * partner's, 3 and 4 the companions'), 0 none */
int portStateSyncBattlePlayers(void);
/* this game's player in the shared battle running now (0 to 3, its controller there: this
 * computer's own controller 1 plays it), -1 a watcher or none */
int portStateSyncBattleSelf(void);
/* players 3 and 4's own fighters (Four fighters, port/coop_extras.h) in the shared battle loading or running here:
 * player 1's game's word (Go), the same in every game: bit 0 seat 3 has one, bit 1 seat 4, with each one's partner
 * (1-7) and the member it wears (portMemberWorn: 8-34 a Paper Mario 64 partner, a Pixl or one of Luigi's partners)
 * in member[k] and worn[k] (k 0 seat 3, 1 seat 4; 0 none; either may be NULL). decideExtras takes it in every game, player 1's too, and
 * applies the battle's own rules to it. -1: no shared battle here (the game decides from its own field) */
int portStateSyncBattleExtras(int member[2], int worn[2]);
/* battle_seq_command.c's Change Partner: member m (port/members.h) may be listed. In a shared battle only one every
 * game in it can bring out (his game linked and on in each: player 1's word, Go.games, the same list in every game);
 * 1 with no shared battle */
int portStateSyncBattleMemberOk(int m);
/* seq_battle.c before battle_init: 1 while a shared battle waits for the other game to get there */
int portStateSyncBattleGate(void);
/* The shared battle's hooks in the battle's own code (battle_seq.c, battle_event_cmd.c; each returns
 * at once with nothing touched when no shared battle runs). work: the BattleWork.
 * The step gates (btlseqMove; gate 0 the next actor, 1 an action over, 2 a phase event over, 3 a
 * phase begins): Wait is 1 while a follower lacks player 1's step (the sequence stays where it is);
 * Step gives player 1's verdict (player 1's game: its own, sent with its snapshot; a follower's:
 * player 1's, its snapshot taken). */
int portStateSyncBattleWait(void* work, int gate);
int portStateSyncBattleStep(void* work, int gate, int ours);
/* tests (a hang's report): where the shared battle's waits stand, in the log */
void portStateSyncBattleDebug(void);
/* tests (the auto-battle's hang watch): how long this game has waited on another game's word in its shared
   battle, in ms (0: not waiting), its start's waits (the invitation's answers, the go, the loading) too. A
   slower game's turn isn't this game's hang: its frames race on meanwhile */
unsigned portStateSyncBattleWaitMs(void);
/* evt_npc_battle_start: 1 when this game already won this NPC's script battle with the other players, here and
   not long ago, as another player's (its own script coming to the same fight later): the script goes on as after
   that win, with no second battle (statesync_battle_pc.c) */
int portStateSyncScriptBattleFought(const void* npc);
/* Playing together, a guest's room is the host's: a map change this game's own copies of the room's scripts come to
   (evt_bero_mapchange, a fall's reload in mario_sbr.c) waits for the host's game to go. 1: held; bero is kept, so the
   follow comes in by the same entrance if that is where the host goes (statesync_coop_pc.inc). 0: not such a guest */
int portStateSyncMapChangeHeld(const char* map, const char* bero);
struct EventEntry;
/* a script's USER_FUNC: waits here for as long as this game is such a guest: what follows is the host's Mario's own
   (Bowser's death on his stages, rels/kpa: the guest's copy of him stands where the host's was last heard of, below
   the floor when that word is late, and died of it alone) */
int portEvtHostsOwn(struct EventEntry* event, int isFirstCall);
/* btlseqAct 0x6000006: 1 while this game waits for the random numbers for the action (from the game of the
 * player whose unit acts, A's for the enemies: that game itself never waits) */
int portStateSyncBattleExec(void* work);
/* btlseqMove 0x5000006, a unit's phase event about to run (a BattleUnit): its scripts draw from numbers of
 * their own, as an action's do, made from the step's (the same in every game, whenever each runs them) */
void portStateSyncBattlePhaseEvt(void* unit);
/* evtmgrMain, each event's turn (an EventEntry): the acting unit's scripts (by EventEntry.unitId) draw from
 * the action's own random numbers in a shared battle, the same in every game, never from those the rest of
 * each game draws from; a stage event (portStateSyncBattleStageEvent) and its children from its own (Begin
 * swaps them in, End back) */
void portStateSyncBattleEvtBegin(void* entry);
void portStateSyncBattleEvtEnd(void);
/* The stage's events in a shared battle (battle_stage_object.c: a falling object, the iron frame, the nozzles'
 * turns and bursts, a background set falling, the units' ceiling-fall reactions): the stage decides each in the
 * same moment of every game (an action's script, a step of the battle's sequence), but its event runs once the
 * others are over, a different number of frames later in each game, and draws its picks (a target, a dodge, a
 * status) then. So each stage event draws from random numbers of its own, the same in every game (from the
 * battle, the step and its order in the step), never from the rest's. `what` names it in the log */
void portStateSyncBattleStageEvent(void* entry, const char* what);
/* a stage decision (the nozzles' type at the first turn, an attack's aftereffect on the stage) or another pick
 * outside the action's numbers (Lucky Start's status): its draws from the stage's own numbers in a shared battle,
 * made from the battle, the step and the decision's order in it (Begin: 1 swapped, *keep the rest's; End puts
 * them back; 0 inside a stage event or another decision, which draw on with their own) */
int portStateSyncBattleStageDrawBegin(unsigned* keep);
void portStateSyncBattleStageDrawEnd(unsigned keep);
/* tests: $TTYD_STAGE_FORCE, BattleDebugFlags the stage's events are forced with (0 none) */
unsigned portStateSyncBattleStageForce(void);
/* tests: $TTYD_STAGE_NOZZLE_TYPE (0..3), the battle's nozzle type in place of its draw (0: with a forced nozzle
 * work, the stage's dry-ice fog); -1 none */
int portStateSyncBattleNozzleType(void);
/* a draw by chance of the acting unit's scripts in a shared battle (btlevtcmd_ChoiceSamplingEnemy,
 * btlevtcmd_DrawLots, btlevtcmd_GetRandomValue, evt_sub_random): the deciding game's (A's for an enemy).
 * Wait, before this game's own draw: 1 the script waits for the decider's; Done, after it: the decider's
 * game sends its draw, another takes the decider's in its place (a target: in targets'
 * BattleWorkWeaponTargets; a value: in [0, max)) */
int portStateSyncBattleDrawWait(void* event, int unitId, int first);
void portStateSyncBattleTargetDone(void* event, int unitId, const void* targets, int* unit, int* part);
void portStateSyncBattleDrawDone(void* event, int unitId, int* value, int max);
/* btlseqAct 0x6000002: -1 this game's player chooses (BattleCommandInput), 0 another player's choice
 * hasn't come, 1 it's taken; Made: this game's player chose (the others take it) */
int portStateSyncBattleCommand(void* work);
void portStateSyncBattleCommandMade(void* work);
/* each frame this game's player's menu is open: where it is, to the others when it changed (the others show it:
 * statesync_battle_mirror_pc.inc) */
void portStateSyncBattleCommandView(void* work);
/* tests (flows "until battle shown="): another player's menu shown here, its command state (2 the ring, 7 a list,
 * 11 the target...), -1 none */
int portStateSyncBattleShown(void);
/* btlevtcmd_ResultAC (running: the command still going here): 1 the script waits for its player's
 * outcome; btlevtcmd_ResultACDefence: the guard (checked here, or its player's; 1 waits);
 * btlevtcmd_ACRGetResult: the Stylish timing (1 waits) */
int portStateSyncBattleAcResult(void* work, int running);
int portStateSyncBattleGuard(void* event, void* unit, void* weapon, int first);
int portStateSyncBattleStylish(void* event, int first, int* result, int* frame);
/* the dungeon master's picks (dungeon_master_aurora.c): that place's decisions are another game's
 * now; its pick sent (kind 0 the move: the option, its target, all the enemy's own; 1 a target as
 * the script runs: the answer and the target); another game's taken: 1 taken, 0 not yet, 2 never
 * (this game's own stands) */
int portStateSyncBattleRemote(int place);
/* the shared battle's place of a co-op seat's player (-1 when it isn't in the battle; seat - 1
 * outside one); the place that plays character r (0 Mario, 1 the partner, 2-3 the companions) and the
 * character a place plays (a guest in seat 1 plays Mario: Go.roles); themselves outside a shared battle */
int portStateSyncSeatPlace(int seat);
int portStateSyncBattlePlaceOf(int character);
int portStateSyncBattleCharacterOf(int place);
/* a duo move's half (duo_pc.c; half 0 the hero's, 1 the second unit's) in a shared battle: Mine -1 no
 * shared battle (the game's own controllers as ever), -2 another game judges it, else the controller
 * this game reads it from; Put: judged here (the result, the press's frame, the presses mashed), the
 * others take it; Take: 1 taken, 0 not yet, -1 never (a miss) */
int portStateSyncBattleDuoMine(void* unit);
void portStateSyncBattleDuoPut(int half, int result, int at, int count);
int portStateSyncBattleDuoTake(void* unit, int half, int* result, int* at, int* count);
/* ... a half (or a Bros. Attack's beat, bros_attacks_pc.c) another game judges, due on this screen and not taken yet,
   called each frame it's due: 1 once it's been late too long (A: a miss every game takes), the caller takes it as
   missed; else 0 (a follower: always 0, A's miss comes to it as the outcome) */
int portStateSyncBattleDuoLate(void* unit, int half);
/* ... this game's own half or beat (judged here and sent), on a follower: the verdict of player 1's game on it (A's
   is the one every game plays: the result taken there, or a miss when it came too late there): 1 with A's values, 0
   not yet (wait), -1 none to wait for (this game's own stands) */
int portStateSyncBattleDuoVerdict(void* unit, int half, int* result, int* at, int* count);
void portStateSyncBattlePut(int kind, int a, int b, int c);
int portStateSyncBattleTake(int kind, int place, int* a, int* b, int* c);
/* the other game was refused (another build of Paper Cut, another disc version, other mods on):
 * why, in English (portTr it); "" when not */
const char* portStateSyncRefused(void);

/* The Start menu's Online tab (pause_online_aurora.c). Strings are English (portTrGame them). */
enum {
    PORT_SYNC_OFF,     /* not on */
    PORT_SYNC_WAITING, /* on: the host waiting for the other, the guest reaching the host */
    PORT_SYNC_LINKED,  /* playing together, each in their own game */
    PORT_SYNC_FAILED,  /* can't go on: portStateSyncNote says why (Leave, then try again) */
};
/* this player hosts: a room on the relay (byAddress 0), or on port (by address); 0 when it can't
 * start (portStateSyncNote) */
int portStateSyncHost(int byAddress, int port);
/* joins: a room code (with or without its dash) or an address (host[:port]) */
int portStateSyncJoin(const char* text);
void portStateSyncLeave(void);
/* the app closing on purpose (the window closed, Quit): this game leaves its room first, as Leave does, so the others
   are told at once (a host passes the room on with succession, else its goodbye) instead of waiting out a drop */
void portStateSyncAppQuit(void);
/* tests (input step "online stall MS"): this game stands still MS milliseconds, nothing read or sent */
void portStateSyncTestStall(int ms);
/* tests (input step "online enemy_to_seat"): $TTYD_SYNC_ENEMY_TO_SEAT's enemy put now (its frame 0: this step) */
void portStateSyncTestEnemyToSeat(void);
int portStateSyncPhase(void);
const char* portStateSyncCode(void); /* the room's code as shown (K7P2-QX9M), "" when not in a room */
int portStateSyncPort(void);         /* hosting by address: the port, 0 otherwise */
const char* portStateSyncNote(void); /* the last refusal or failure (English), "" none */
/* the relay said its day is mostly used (relay 0.5.1 "busy" to a new host): PORT_SYNC_RELAY_BUSY, else ""
   (for the Multiplayer page to show; the room plays on) */
#define PORT_SYNC_RELAY_BUSY "The online service is busy today: new rooms may be turned away until midnight UTC. Connecting by address still works."
const char* portStateSyncRelayBusy(void);
/* the relay said its day is over soon, every room closed then: how often it said so (0: it didn't), and the last
   word's minutes; and the day over, this game's room closed by it */
int ssNetDayEnds(int* minutes);
int ssNetDayOver(void);
/* tests: a pose sent or come ("out", "in"), statesync_pc.c */
void ssLookTrace(const char* way, int who, int type, const void* p, size_t n);
/* the host, linked: a versus fight with the other player (the Versus page's set-up; the host's
 * side Mario's, the guest's Luigi's), started in both games; 0 and why (English) when it can't.
 * 1: asked; the host's own fight starts once the other player says yes (dropped, with a notice,
 * on a no or no answer) */
int portStateSyncVersus(const char** why);
/* the host's versus fight asked for and not begun yet: waiting for the other player's yes, then for the
   fight's start (1) */
int portStateSyncVersusPending(void);
/* the host's opponent for it (a player number, 0 none; a guest's: the host), how many it can
   choose from, and the next one (dir -1 or 1; 0: back to the first, the lowest player number): players 3
   and 4 too */
int portStateSyncVersusOpponent(void);
int portStateSyncVersusChoices(void);
void portStateSyncVersusStep(int dir);
/* a scene of the other player's holds this one (layer 4): the notice over the picture */
int portStateSyncWatching(void);
/* watchers: a guest that joins to watch follows the host's game (warped along, its own Mario
 * hidden) and plays shared battles from the players' controllers, never waited for. The choice
 * for the next join (or $TTYD_SYNC_WATCH=1); this game watches now */
void portStateSyncWatchNext(int on);
int portStateSyncWatcher(void);
/* a guest's or a watcher's: the host's Play as pick as its last word had it (the hero of the world this game
   follows), -1 not heard yet or this game is the host */
int portStateSyncHostPick(void);
/* A map change by no entrance (seq_mapchange.c's _load): where this game arrives when it follows another
 * player into the room (a co-op guest or a watcher after the host, a scene's pull): the other player's
 * place there, 1; 0 the game's own (0, 0, 0). Without it Mario stood at the room's origin for the first
 * frames, and a script that waits for him past a line took him there: tik_01's Goomba bullies' scene
 * played in a co-op guest's copy of the room alone) */
int portStateSyncArrivePlace(const char* map, float* x, float* y, float* z);
/* no place then, the room loaded since and its script not begun: 1 the place now, -1 not yet (the host's game loads the
   room still: asked again next frame, 5 s at most), 0 none to wait for */
int portStateSyncArriveLate(const char* map, float* x, float* y, float* z);
/* The room list (the relay's: docs/ONLINE_RELAY.md): the next room this game
 * hosts is listed under this name, open to anyone (NULL: not listed; $TTYD_SYNC_LIST=<name> in
 * tests); the version its listing names ("sync-p" and PORT_SYNC_PROTOCOL, below: every game that can
 * play with this one, whatever its build, lists and finds it there; "-h" after it on the headless test
 * build; 0.4.x's rooms, listed under their release, never mix in);
 * the list of these rooms fetched again (port/settings/features/online_prefs.cpp, Aurora: read with
 * port/include/port/online_menu.h's portOnlineMenuList*) */
void portStateSyncListAs(const char* name);
const char* portStateSyncListVersion(void);
void portStateSyncListRefresh(void);
/* A list of its own (the raid's open lobbies: "-raid<WEEK>"): rooms hosted (or taken on by succession) while
   the tag is set are listed under portStateSyncListVersionTagged, apart from the plain room list. "" none. */
void portStateSyncListTag(const char* tag);
const char* portStateSyncListVersionTagged(void);
/* tests ($TTYD_SYNC_TEST_RELAY, the headless build: no https): the stand-in relay's /rooms text under a version,
   blocking up to 3 s; 1 when it answered. Never while a room's session runs (one test connection). */
int portStateSyncTestRoomList(const char* version, char* text, size_t cap);
/* the note (portStateSyncNote) says the other game plays another protocol (PORT_SYNC_PROTOCOL, below):
 * 1, with the two games' builds (the other's, this one's: "0.5.0+b8bd3cb92"), shown for information
 * under the note; 0 otherwise */
int portStateSyncRefusedBuilds(const char** theirs, const char** mine);
/* a game that joined a shared battle under way: how many times faster than real time its frames
 * come until it has caught up with the players (speed_aurora.c), 1 otherwise */
int portStateSyncCatchUp(void);
int portStateSyncCatchUpHidden(void); /* ... behind the closed curtain: nobody sees it race */
/* evt_msg.c: a script's text box opened (its message's name, or "DIRECT" and the text; the NPC
 * speaking; its window): a scene's, shown to the player pulled into it (layer 4) */
void portStateSyncSceneText(const char* tag, const char* text, const char* speaker, int window);
/* msgdrv.c: more text in that text box (msgWindow_Add: the conversation goes on in it), shown there too */
void portStateSyncSceneTextAdd(const char* text, int window);
/* evt_msg.c: a script's choice opened (its message's name, or "DIRECT" and the text; its window): the scene's
   players see it, its cursor as its reader moves it (the reader's game's keys choose) */
void portStateSyncSceneSelect(const char* tag, const char* text, int window);

/* Players' names: each game's PLAYER messages carry its player's (the Online tab's "Your name",
 * port/include/port/online_menu.h; $TTYD_SYNC_NAME in tests). Player 1..4's (this game's own too)
 * as UTF-8, at most SS_NAME - 1 bytes of whole characters, without control characters or the
 * game's and menus' markup (< > { }): another player's is untrusted text. "" when that player
 * hasn't been in this session (one gone quiet keeps theirs: ssPeerOf says who plays now), or has
 * no name. */
#define SS_NAME 32
const char* portStateSyncPlayerName(int player);
/* the same in the game's encoding (Latin-1 on the US and EU releases, ASCII on the JP one), for
 * the game's font; "" as above */
void portStateSyncPlayerNameShown(int player, char* out, size_t size);
/* The Playbill's title worn (port/include/port/playbill.h), 0.6.0: each game's PLAYER messages carry its
 * player's title's id ("title.critic", "rank.rogue"), never its text, in a field at the message's end (an
 * older game's shorter message is taken: no title; an older game takes the longer one). The Aurora build sets
 * the source (playbill_aurora.c): own gives this game's player's id ("" none), nameOf an id's name in the
 * game's encoding (NULL: unknown here). Player 1..4's id ("" none, or an older game), and its name shown ("" none
 * or unknown). */
void portStateSyncTitleSource(const char* (*own)(void), const char* (*nameOf)(const char* id));
const char* portStateSyncPlayerTitle(int player);
/* this game's own, online or not (race rooms send it too: port/race_room.h), "" none */
const char* portStateSyncTitleOwn(void);
const char* portStateSyncPlayerTitleShown(int player);
/* the Lua mods (port/include/port/lua_mods.h) run fully only when every player playing with this
 * game has the same set (each game's PLAYER messages carry its hash), as 0.4's hello
 * decided: 1 the same (or not online), 0 another's differs (they're paused; HUD-only ones draw) */
int portStateSyncLuaSame(void);
/* fast travel online (port/include/port/fast_travel.h) only when every player agrees: each game's
 * PLAYER messages carry its own setting; 1 every other player playing with this game has it on (or
 * not online; watchers don't count), 0 one hasn't */
int portStateSyncAllTravel(void);

/* Invite links, papercut://join/<CODE> (port/settings/features/invite.cpp hands them in from the
 * system: the arguments, an open-URL event, Android's intent). The link's room code (8 characters,
 * no dash), 1; 0 when the text isn't one. The format is 0.4's, unchanged. */
int portStateSyncInviteCode(const char* url, char* out, size_t size);
/* the link to this game's room (papercut://join/K7P2-QX9M); 0 when it isn't in one */
int portStateSyncInviteLink(char* out, size_t size);
/* The launcher's Online tab: the game about to start goes online once it runs (host: a new room,
 * or by address on port when byAddress; else join code, a room code or an address; watch: join to
 * watch). $TTYD_SYNC_INVITE=<link> (tests) joins the link's room the same way. */
void portStateSyncLaunch(int host, int byAddress, const char* code, int port, int watch);

/* ---- internal, between the statesync files ---- */
/* Every message crosses between different programs (Windows, macOS, Linux, Android and iOS builds of
   the same version): a message struct is fixed-width fields only, never a pointer, a long or a
   bit-field, and its size is checked here at compile time on every compiler that builds the game.
   A size that differs means a layout that differs: the build fails instead of the games disagreeing. */
#define WIRE_SIZE(T, n) _Static_assert(sizeof(T) == (n), #T ": a message's layout must be the same in every build")
/* Which games play together online: the same disc and the same PORT_SYNC_PROTOCOL, whatever their
   builds (two builds of one release a commit apart, a phone's and a computer's). Bump it by one when
   the games would no longer agree: a message's layout or meaning (these files' messages, the battle
   sync's, the progress snapshot), a rule every player's game must apply alike (what is synced, what
   a shared battle or the room decides), or the relays' list (a room code names its relay by its place
   in it: port/include/port/online.h's TTYD_ONLINE_RELAY). The hello carries it, the room list lists by it ("sync-p<N>"),
   and the refusal says which side is older. tools/port/sync_protocol.py (testpass.py lint) fails when
   the messages' layouts change and it doesn't; after the bump, "sync_protocol.py --update" writes its
   record (tests/port/sync_protocol.txt) again. (0: a build from before it, which compared whole build
   strings: always older.) */
#define PORT_SYNC_PROTOCOL 14 /* (14, 0.7.1: 0.7.1 plays only with games of its own protocol (the owner's decision: 0.7.0 is
                                refused, each side told who updates). The layouts are 13's with 0.7.1's additions
                                (port/online_wire.h), still said by the abilities.
                                13: remake_quality each device's own (never a session rule); the hello's links (what the guest's device has linked) and match (the host's
                                luigi_partners, pm64_partners and Pixls settings, Hello 592 bytes): a guest whose
                                switches differ takes the host's for the session instead of being refused; only a
                                game the guest hasn't linked, or user mods, still refuse.
                                12: Luigi's partners as members 29..34: the Change Partner kind's friend bits (pm64.h
                                PM64_BTL_LUIGI, the battle choice's partyKind taken up to 0x7FFF), worn members and
                                players 3 and 4's fighters up to 34, their looks PORT_LOOK_LUIGI + f on the seats, the
                                "luigip" token in the hello's mods (every player the same).
                                11: players 3 and 4's field actions: a first strike (PORT_COOP_ACT_STRIKE) and
                                Goombella's Tattle (PORT_COOP_ACT_ABILITY from seats 3 and 4); the partner relay's
                                free switch on their turns (decided by each game alike, nothing more crosses);
                                players 3 and 4's own fighters (Go.extras, 56 bytes, LateGo 64; SnapUnit.role;
                                Invite.extraKind, 2740) and field moves (ABILITY from seats 3 and 4, held per seat,
                                the baton seat (portCoopBatonSeat) in the seats' word, C_SEATS v[4] bits 25-27);
                                "four_fighters" and "coop_moves" the session's rules.
                                10: unified party members / standalone partners state sync layout.
                                 9: a shared battle's invitation carries its entry manifest (the story follower, the
                                enemies' unit types: Invite, 2712 bytes) and a game that can't build exactly that
                                watches from the field (B_DECLINE data[0] why); with three or four players the
                                partner's turns go round players 2-4 by the battle's turn count (the partner relay).
                                8, 0.6.0: co-op pings are a message, SS_R_PING (39), not pad bits.
                                7, 0.6.0: the Playbill's title in PlayerMsg, 568 bytes (536 before).
                                6, 0.6.0: playing together the host's world is the only one: a guest sends no
                                progress, keeps a mirror of the host's world from its deltas (SS_R_WORLD: absolute
                                values, a revision and a hash) and pins its game to it; SS_R_WSNAP, SS_R_WHAVE; the
                                party modes' range is SS_R_MODES..SS_R_MODES_END (80).
                                2: a co-op guest walks its own character, SS_MSG_OWN, and plays its field actions,
                                SS_R_COOP_ACT; in a shared battle each player's own unit's action starts from their
                                game's random numbers (B_EXEC from its place), each follower beats to A (B_AT sub 1)
                                and A takes an outcome that came too late as a miss, sent marked (Hdr.pad):
                                statesync_battle_pc.c. 3: in a shared battle an action's scripts draw from random
                                numbers of their own, and its draws by chance (an enemy's target, its move) are
                                the deciding game's, sent as it draws them (B_RES R_PICK). 4: the host's PLAYER word
                                carries each number's session count (sessEpoch: a guest forgets another guest's
                                words when a new player takes that number), SS_R_COUNTS_ABS a sequence after its
                                counts, and more of the settings are the session's field rules;
                                the room's digest (SS_MSG_ROOM), the progress digest's stats and area
                                (DigestMsg), a step's stage and turn (SnapStage), a defeats record that
                                defeats its enemies; the acknowledgement is u32 expect, u32
                                flags (ACK_GAP), u32 the held ones' mask; the direct connection's
                                SS_R_DIRECT and its packets (port/online_ice.h). 5: a walked character's facing in
                                its OWN word, and a scene's text boxes and choices mirrored page by page
                                (SS_R_SCENE's text, select and their ends)) */
/* the connection (statesync_net_pc.c) */
enum {
    SS_MSG_HELLO = 1,  /* never through the faults */
    SS_MSG_ACK = 2,    /* u32 next seq expected */
    SS_MSG_PING = 3,
    SS_MSG_REL = 4,    /* u32 seq, u8 inner type, payload: reliable, in order, once */
    SS_MSG_PLAYER = 10, /* unreliable: the latest wins */
    SS_MSG_NPCS = 11,
    SS_MSG_MOBJS = 12,
    SS_MSG_FWD = 13,    /* the host's: u8 origin player, u8 type, payload: a guest's message for the others */
    SS_MSG_PAD = 14,    /* a co-op guest's: its controller, the last frames (to the host) */
    SS_MSG_OWN = 15,    /* a co-op guest's: its own character as its game walks it (to the host) */
    SS_MSG_ROOM = 16,   /* the room's owner's: its room's digest, every 5 s (statesync_room_pc.c "the room's digest") */
    /* 0.7.1 (port/online_wire.h), only to a game that said it takes them (SS_ABIL_*, below); PLACE to every game of protocol 14 */
    SS_MSG_SEEN = 17,   /* the clock of the newest place taken, per player */
    SS_MSG_MARIO = 18,  /* a co-op guest's in Mario's seat: its own Mario (to the host) */
    SS_MSG_PLACE = 19,  /* where a player is now, no more: between two of its PLAYER or OWN messages, by a direct line with
                           room only (PlaceHead) */
    SS_MSG_DELTA = 20,  /* any of the unreliable ones above, as what changed in it (port/online_delta.h): the link layer
                           makes it whole again */
};
/* inner types of reliable messages */
enum {
    SS_R_SNAPSHOT = 1, /* the whole shared progress: merged on a (re)join */
    SS_R_GSWF = 2,     /* (u16 word, u32 set, u32 clear)... */
    SS_R_GSW = 3,      /* (u16 index, u8 value)... */
    SS_R_GSW0 = 4,     /* s32: the story's step (max) */
    SS_R_LSWF = 5,     /* area[4], (u16 word, u32 set, u32 clear)... */
    SS_R_LSW = 6,      /* area[4], (u16 index, u8 value)... */
    SS_R_ITEMS = 7,    /* (u8 list, s16 id, s8 delta)... */
    SS_R_COUNTS = 8,   /* s16 coins, star pieces, shine sprites deltas */
    SS_R_STATS = 9,    /* Mario's level and the partners: max */
    SS_R_DIGEST = 10,  /* hashes of the shared progress, for the logs */
    SS_R_COUNTS_ABS = 11, /* the host's: s16 coins, star pieces, shine sprites as they are (deltas clamped at 0
                             don't add up in every order: the host's word settles them) */
    /* playing together (protocol 6, statesync_world_pc.inc): the host's world, the only one */
    SS_R_WORLD = 12, /* the host's: u32 rev, u32 base (rev - 1), u64 hash after, u16 ops, u32 host session, ops
                        (u8 op, its payload: absolute values) */
    SS_R_WSNAP = 13, /* the host's: u32 rev, u32 host session, u64 hash, the whole world (Progress) */
    SS_R_WHAVE = 14, /* a guest's: u32 rev (0: nothing), u64 hash, u32 host session: what its mirror holds */
    SS_R_NPC_DEAD = 20,  /* map[16], name[32] */
    SS_R_ITEM_GONE = 21, /* map[16], name[16], s32 id, f32 x,y,z */
    SS_R_MOBJ_GONE = 22, /* map[16], name[16] */
    SS_R_MOBJ_HIT = 23,  /* map[16], name[16], s32 state */
    SS_R_DEAD_HELD = 24, /* the defeat records this game keeps by its own rule (map[16], s32 mask)..., and the map
                            whose enemies it just let come back (statesync_room_pc.c, portDefeatsMapLoad) */
    SS_R_ROOM_ASK = 25,   /* a co-op guest's, to the host: map[16], u32 id: the room as the host has it now, please (just
                            come into it, back from a battle or a lost link) */
    SS_R_ROOM_STATE = 26, /* the host's answer, to that guest: u32 id, the room's digest (as SS_MSG_ROOM's) */
    SS_R_BATTLE = 30,    /* battle together (statesync_battle_pc.c) */
    SS_R_SETTINGS = 31,  /* the host's settings that change play: a shared battle's in both games */
    SS_R_COOP = 35,      /* co-op: seats, the host's pick, the team bonus (statesync_coop_pc.inc) */
    SS_R_COOP_SAVE = 36, /* co-op: the host's save as it stands, for each guest's copy (coop_save_pc.c) */
    SS_R_COOP_ACT = 37,  /* co-op: a guest's field action and the host's answer (statesync_coop_pc.inc) */
    SS_R_ROSTER = 38,    /* the host's: every player number's entry (in the room, session count, name), to a new
                            player at once and to everyone on any change (statesync_pc.c) */
    SS_R_PING = 39,      /* co-op: a player's ping (u8 seat, s16 x, z in steps, map[16]), through the host */
    SS_R_SCENE = 40,    /* scenes together */
    /* 0.7.1 (port/online_wire.h), only to a game that said it takes them (SS_ABIL_*, below): 41 to 47 are taken at
       once, never kept for after a battle, and never passed on inside SS_R_FWD */
    SS_R_PIECE = 41,     /* a long message in pieces (the link layer joins them) */
    SS_R_ROOM_GO = 42,   /* a guest's: may it go to that room alone */
    SS_R_ROOM_OK = 43,   /* the host's: yes, or why not */
    SS_R_TX = 44,        /* a lone guest's changes, counted once */
    /* 45 is free: never sent (the host's HP, FP and Star Power go as the co-op's C_VITALS, which 0.7.0 passes by) */
    SS_R_CALL = 46,      /* come to me, call everyone, go to; the answer */
    SS_R_SHOP = 47,      /* the host's: its shops' points, prizes and stock, to a guest that may split up */
    SS_R_FWD = 50,       /* the host's: u8 origin player, u8 inner type, payload: a guest's for the others */
    SS_R_MODES = 60,     /* the party modes' (statesync_modes_pc.c): every game's, through the host */
    SS_R_FRIEND = 70,    /* 0.7.1, in their range (M_FRIEND): friends, between the host and one player (port/friends.h) */
    SS_R_MODES_END = 80,
    SS_R_DIRECT = 90, /* the connection's own: the direct connection's offer, answer, candidates
                         (port/online_ice.h PortIceSig + text); never the game side's, never forwarded */
};
/* What a game takes beyond protocol 13's messages (0.7.1, protocol 14): each says it in its hello (Hello.abil: a part
   switched off isn't said), and a message or a field that needs one goes only over a link whose both ends said it.
   Never move a bit. */
enum {
    SS_ABIL_PIECES = 1,   /* takes long messages in pieces */
    SS_ABIL_TURN = 2,     /* takes the hidden route, using only its own relayed address */
    SS_ABIL_PARTS = 4,    /* takes enemy lists in parts */
    SS_ABIL_SEEN = 8,     /* answers with the newest place it has */
    /* 16 is free: never said */
    SS_ABIL_FRIEND = 32,  /* can make friends */
    SS_ABIL_APART = 64,   /* can split up */
    SS_ABIL_CALL = 128,   /* takes "Come to me" and "Call everyone" */
    SS_ABIL_MARIO = 256,  /* a guest in Mario's seat may lead */
    SS_ABIL_DELTA = 512,  /* takes messages as what changed in them */
};
/* the party modes' messages (statesync_modes_pc.c), from player `from` */
void ssModesRel(int from, int type, const uint8_t* p, size_t n);
/* The roguelike online (port/src/aurora/rogue_net_aurora.c, docs/ROGUELIKE.md "Online"): its own words (kind:
   its own numbers, payload up to 2 KB), reliable, to a player or SS_ALL, through the host (a guest's to another
   guest goes by the host). One message type of the modes' range (statesync_modes_pc.inc's M_ROGUE); a game
   without it logs it as not known, so the protocol is the same: the roguelike asks every player's hello before a
   run together. Heard: portRogueNetRel(origin, kind, payload, n) (Aurora only). */
void portStateSyncRogueSend(int to, int kind, const void* p, size_t n);
void portRogueNetRel(int origin, int kind, const uint8_t* p, size_t n);
/* 0.6.0, two more of the modes' range, the same way (an older game logs them as not known; the protocol stays):
   - Lua party modes (port/mods/lua_host.cpp, docs/LUA_MODDING.md "Party modes online"): the host's words to a
     player or SS_ALL, a guest's to the host only (never on to the others: the host's game runs the mode), up to
     4 KB. Heard: portLuaPartyRel(from, payload, n) (with mods only).
   - Letters from friends (port/letters.h): this game's letters address to everyone in the room, through the host.
     Heard: portLettersHeard(origin, address). */
void portStateSyncLuaSend(int to, const void* p, size_t n);
void portStateSyncMailSay(const char* address);
/* tests: a request of the stand-in relay's web side ($TTYD_SYNC_TEST_RELAY; statesync_net_pc.c): its status (0 no
   answer) and text */
int ssNetTestAsk(const char* path, const char* body, char* out, size_t cap);

/* The party games (quiz_aurora.c, cards_aurora.c) with each player in their own game: the host's
 * game plays the show and sends its state; a guest's shows it and sends its player's presses.
 * portStateSyncPartyRole: 0 not linked (the game's own), 1 the host, 2 a guest. game: the party
 * game's own number (the same in every game). */
#define PORT_PARTY_QUIZ 1
#define PORT_PARTY_CARDS 2
int portStateSyncPartyRole(void);
void portStateSyncPartyState(int game, const void* state, size_t n); /* the host: to every guest */
/* a guest: the host's last state (its length, -1 none yet or another game's); *version grows by
 * one each new one */
int portStateSyncPartyStateGet(int game, void* out, size_t cap, unsigned* version);
void portStateSyncPartyPress(int game, unsigned short buttons); /* a guest: its player's presses */
unsigned short portStateSyncPartyPressed(int player);          /* the host: player 2..4's, taken */
/* a guest leaves the host's party game on its own (Z, or B where the host's first controller's B leaves): the
 * guest's game closes it at once and tells the host, whose game plays on without that player (the quiz) or
 * ends it (the duel against that player); the other guests see it in the host's next state. The host: the
 * players who left game `game` since it last asked (bit p for player p), taken */
void portStateSyncPartyLeave(int game);
unsigned portStateSyncPartyLeft(int game);
int portStateSyncPlayerInRoom(int player); /* player 1..4 still linked to the room (heard from lately or not) */
int portStateSyncPlayerCardArenas(int player); /* and their game has the card duels' stages (port/cards_arena.h) */
int portStateSyncRoundRooms(void); /* every game this one is linked to knows a Bingo round's own lockout room (0.7.1's not) */

/* The raid boss (raid_aurora.c) with each player in their own game: the host starts it, and each
 * guest's game starts the same raid; the boss fight is one shared battle (the host's script's,
 * the guests join it). While a raid runs, the progress isn't shared either way (the lent loadout
 * isn't anyone's): its changes wait, and the game's own is the shadow again after. */
int portStateSyncPlayersNow(void);  /* this game and every other playing with it now (1: not linked) */
/* the same, counting every player still linked, heard from lately or not (one loading a room is still in it:
   for "left", never PlayersNow's) */
int portStateSyncPlayersLinked(void);
int portStateSyncPlayerHere(int player); /* player 1-4 playing in this room now (this game's own too; 0 not linked) */
int portStateSyncOthersAway(void);  /* the others playing with it now not free in this room's field */
void portStateSyncRaidSend(int week, int players);  /* the host: a raid begun here */
/* a mode under way paid them into this player's own file: the others' too. starPieces: a raid's piece of that week, one
   for the room however many are given it; coins: 0 where every player's game pays them */
void portStateSyncPaid(int starPieces, int week, int coins);
/* The Pit of 100 Trials (PORT_TOGETHER_PIT) or the Paper Tower (PORT_TOGETHER_TOWER) together: the
   host starts it here and in every guest's game (the tower on the host's seed); then whoever goes
   on to the next floor, the others follow them there. 0 and why when it can't. */
struct EventEntry;
#define PORT_TOGETHER_PIT 1
#define PORT_TOGETHER_TOWER 2
int portStateSyncTogether(int kind, const char** why);
/* the Pit's floor pipe (rels/jon floor_inc, before it adds one): from this room's own floor, so a
   player following the others never goes two floors at once */
int portEvtPitFloorShared(struct EventEntry* event, int isFirstCall);
/* a guest: the host's start, once (1), when it is free for it; kept 20 s for one that isn't, and that player told */
int portStateSyncRaidTake(int isFree, int* week, int* players);

#define SS_PLAYERS 4 /* the host (player 1) and up to three guests, by address */
#define SS_ALL 0     /* a message to every other player */

int ssNetStart(void);    /* reads the environment; 0: not on */
/* starts it (the menu): host or join, by a room (where: its code; a host's NULL or "new": a new
 * one) or by address (where: the host's, port: a host's own) */
int ssNetBegin(int host, int room, const char* where, int port);
void ssNetStop(void);
int ssNetRoom(void);
const char* ssNetCode(void);
int ssNetPort(void);
const char* ssNetNote(void);
void ssNetPump(unsigned frame);
int ssNetConnected(void);       /* linked to any other player */
int ssNetLinked(int player);    /* linked to that player (a guest: only the host, 1) */
int ssNetAllRules071(void);     /* every game linked now has 0.7.1's Remake rules (portStateSyncRules071) */
int ssNetMe(void);              /* this game's player number: the host 1, a guest 2..4 (0 before the host says) */
int ssNetIsHost(void);
unsigned long long ssNetMs(void);
/* to one player (a guest reaches only the host, 1) or SS_ALL; unreliable, reliable */
void ssNetSendTo(int player, int type, const void* p, size_t n);
void ssNetSendRelTo(int player, int type, const void* p, size_t n);
void ssNetSend(int type, const void* p, size_t n);    /* unreliable, to all */
void ssNetSendRel(int type, const void* p, size_t n); /* reliable, to all */
/* the reliable messages to player so far, as a mark (its link's next sequence; 0 with none), and whether every one
   up to a mark is acknowledged (or the link began again since) */
unsigned ssNetRelMark(int player);
int ssNetRelAcked(int player, unsigned mark);
/* unreliable, in a room at the next 3 frames even if its kind may wait (a place whose player's state changed) */
void ssNetSendToNow(int player, int type, const void* p, size_t n);
/* a room's pace to that player (statesync_net_pc.c "a room's batches"): the frames places, lists and
 * acknowledgements may wait for its next relay message (0: every 3 frames); watch: a watcher's link */
void ssNetPace(int player, int frames, int watch);
/* a room's light link to that player (0.7.0: its PLAYER words say it takes this game's still places and keep-alive
 * slower, statesync_pc.c "light places"): its keep-alive backs off, the words that only ride along wait longer for
 * a batch, and this game waits longer before calling the link poor. After each new key a normal link until that
 * game says so again (a 0.6.0 game never does) */
void ssNetLight(int player, int on);
int ssNetLightLink(int player);
/* blocks for up to ms waiting for something to arrive (a shared battle's set-up) */
void ssNetWait(int ms);
void ssNetSleep(int ms); /* the tests' pace */
int ssNetRandom(void* out, size_t n); /* n bytes of the system's randomness (a room's code's source); 0 none */
/* a game ending: pumps until every reliable message is acknowledged (at most ms) */
void ssNetDrain(int ms);
void portStateSyncMatchLine(char* out, size_t cap); /* (0.7.0) "Paper Cut V, US disc, mods: none, ..." */
void ssNetRelayNote(const char* word); /* (0.7.0) a play count for the relay's health page ("note WORD") */
void ssNetGuestLeftNote(const char* why); /* a guest leaving by itself, why: "note guest_left" + "note left_WHY" */
/* protocol 13: a guest's settings taken from the host's hello for the session (Luigi's partners, the Paper Mario 64
   partners, Pixls: statesync_net_pc.c joinAdopt), the player's own back when the session ends or is refused; the
   list (key, this player's own, the host's) for the Online page's Rules; the one notice per session */
void ssNetJoinAdoptBack(const char* why);
int ssNetJoinAdoptCount(void);
const char* ssNetJoinAdoptAt(int i, int* own, int* host);
void ssNetHostSettingsNotice(void);
void ssNetAdoptPixls(int ownMoves); /* a guest: the Pixls on for the session, their moves the host's (-1 not told) */
/* 0.7.1's abilities (SS_ABIL_*): what both ends of the link to that player take (a guest's one link is the host's; 0:
   0.7.0, or no link known), what this game offers in this session, and what every game in the room takes (the host's
   word: what needs everyone, as splitting up, asks this one) */
uint32_t ssNetAbil(int player);
uint32_t ssNetAbilOwn(void);
uint32_t ssRoomAbil(void);
/* a session's id: that player's game's (0 none), this game's own */
uint64_t ssNetSessionOf(int player);
uint64_t ssNetSessionOwn(void);
/* the name a session's bundles are counted by (WorldDone.who): made from its id one way, so what everyone reads never
   gives the id away; the same in every game. Of a player's session, or this game's own (player 0); 0 none */
uint64_t ssNetCountName(int player);
/* what that player's game takes, also while its link is down and its place is kept for it: 1, or 0 no such player */
int ssNetAbilKept(int player, uint32_t* abil);
/* what friends prove themselves with on that player's link (port/friends_core.h's binding): 0 none (by address, no key) */
int ssNetBinding(int player, uint8_t out[32]);
/* how this game's try at a room stands ("Play with <friend>", friends_pc.c): in the relay's room; no one hosts it;
   someone does already; key rounds nobody answered; it can't go on, and because the code's second half is wrong */
typedef struct SsTry {
    int in, noHost, taken, silent, failed, wrongCode;
} SsTry;
void ssNetTry(SsTry* t);
unsigned ssPlayerEpoch(int player); /* that number's session count in this room (another game in it: another count) */
int ssNetWaits(int player); /* its new session is held for the friends' proof (portFriendsProve): nothing goes to it */
/* a long reliable message in pieces: 1 sent so, 0 it doesn't go in pieces (send it whole) */
int ssNetSendPieces(int player, int type, const void* p, size_t n);
/* the clock of the newest place of player `of` that player's game said it holds: 1, or 0 not said */
int ssNetSeen(int player, int of, uint32_t* ms);
size_t ssWorldNext(uint8_t* out); /* tests (statesync_world_pc.inc) */
int ssNetTurnAsk(void); /* the relay asked for the hidden route's credential ("turn"): 1 asked */
/* the clock (theirs) player `player` is drawn at on this screen now: what is drawn with the host's Mario is drawn at
   player 1's. 1, or 0 nothing of theirs yet */
int ssDrawnMoment(int player, uint32_t* ms);
/* ... and the room's NPCs, by the clock of the game that runs them (statesync_room_pc.c); its newest moment here */
int ssRoomDrawnMoment(uint32_t* ms);
uint32_t ssRoomOwnerNewest(void);
int ssNetRttMs(int player);   /* the last round trip to that player (the host's guests, a guest's host), -1 none */
/* the connection's state for online_status_pc.c: ms since anything came from that player (-1 not linked); the
   protocol this game plays (this game's own way out down: ssNetSelfDown, below) */
long long ssNetQuietMs(int player);
long long ssNetPongMs(int player); /* since that player last answered a ping (both ways live), -1 never */
unsigned ssNetProtocol(void);
/* the join's last steps, as the game side sees them (statesync_coop_pc.inc): -1 not linked to the host; 0 none
   to wait for (a party game, each player's own game); 1 the host isn't in a game yet; 2 its progress not here
   yet; 3 not in its world yet; 4 in it */
int ssJoinWorldStep(void);
/* the way of that player's messages: none; the relay's WebSocket (or the room's by address: none); UDP from game to game,
   each seeing the other's address (Direct connection); UDP by the hidden route, neither seeing it */
enum { SS_WAY_NONE, SS_WAY_RELAY, SS_WAY_DIRECT, SS_WAY_HIDDEN };
int ssNetWay(int player);
int ssNetOnlyDirect(int player); /* ... and by nothing else (it isn't shaky): no relay message to spare to that player */
int ssNetDirect(int player);  /* the messages to that player go direct (port/online_ice.h), not by the relay */
/* the player can be asked something small: the field, nothing under way in the shared world */
int portStateSyncFieldCalm(void);
/* what this pump reads waited for this game itself (it stood still a while: a load), not for the link */
int ssNetAfterStall(void);
/* the messages to that player (0: to everyone) go direct and by nothing else, and the line has room for a place every
   frame (portIceRoomy) */
int ssNetDirectRoomyTo(int player);
int ssNetAllDirect(void);     /* ... and to every player this game talks to: no relay message to spare */
/* how far past the way there itself that player is drawn here (ms; -1 nothing of theirs yet), and the jitter
   measured (port/net_smooth.h) */
int portStateSyncPlayerSmooth(int player, int* jitterMs);
int ssNetLocal(int player);   /* that player is on this computer or this network (or the room's relay is) */
unsigned long long ssNetOutMs(void); /* when bytes last went onto the wire (the delay log's "out") */
void ssNetPoll(void);     /* the host, as the controllers are read: what came since the frame's pump */
void ssNetFrameEnd(void); /* the frame's end: a room's batches due (every 3 frames) */
void ssNetRemove(int player); /* the host: that player's game turned away for the rest of the session */
void ssNetBan(int player);    /* the host: that player's game turned away if it comes back (ssNetRemove's first half) */
int ssNetPlaceHeld(int player); /* a room's host: a game holds that player's relay place (linked or not) */
/* what this game's hello said of its partners still counts: linked, or (the host) a dropped player's place is kept.
   Alone for that moment, a host that said its switches anew turned away the player coming back */
int ssNetWordHeld(void);
const char* ssNetSummary(void);
/* a phone's app to the background (bg 1: what waits sent now, a tenth of a second at most; close 1, iOS: its
   connections closed cleanly too, its place kept) and back (bg 0: connected again at once when it was long or
   closed) */
void ssNetBackground(int bg, int closeConns);
/* that player said they stepped away for seconds (0: they're back): their quiet isn't a drop meanwhile, and
   their place is kept from a new game */
void ssNetPeerAway(int player, int seconds);
int ssNetRoomBack(void); /* a host asking for the code of a room it had, refused so far: asked again by itself
                            for as long as the relay may hold it */
int ssNetRetry(void); /* Try again, a room's host whose session failed: the same room (code, ticket, players) asked for
                         again; 0 not that, or its code is another game's now */
/* a room's host: guests who may host on without it are in the room now (named), one of them doing so once it has been
   gone afterSeconds. Out of the room that long, it asks the relay whether anyone hosts before it takes its place back;
   RoomPassed: another game does (this session only waits to be left then) */
void ssNetSuccessor(int named, int afterSeconds, int quietSeconds);
/* a guest in a relay room: the relay has held the host's place for this long (ms) and nothing at all has come from it
   (its old connection, dead); 0 when a host was heard, or there is none */
unsigned long long ssNetHostSilentMs(void);
/* with ssNetResumeSet, a host's: its place asked for as no one's in particular (the relay lets it in only if no one
   hosts), never with the ticket, which would close whoever hosts now. Someone does: ssNetRoomPassed */
void ssNetResumeAsk(void);
/* who hosts a room, by 0.7.1's relay (docs/ONLINE_RELAY.md, "Who hosts a room"). HostN: the number of the room's host
   as last heard, 0 when the relay doesn't number them. The host's words: Succ, who may host on after it (player
   numbers in their order; again whenever they change); Pass, that player may take the room now (0: called off); Over,
   the room ends with this Leave. ResumeHost, after ssNetResumeSet: how the ticket is meant */
enum { SS_HOST_OWN = 1, /* the host's own place again, as number n */
       SS_HOST_TAKE,    /* a player's ticket, for the place of host n */
       SS_HOST_WAS };   /* an earlier host's ticket, for a player's place */
unsigned ssNetHostN(void);
void ssNetHostSucc(const uint8_t* players, int count);
void ssNetHostPass(int player);
void ssNetHostOver(void);
void ssNetHostedSet(const char* code, const char* ticket, unsigned n); /* a code hosted here last (Play again) */
void ssNetResumeHost(unsigned n, int how);
int ssNetTaking(void); /* this game asked for the host's place as a player and isn't in it yet */
int ssNetRoomPassed(void);
int ssNetHostGoneWord(void); /* a guest in a relay room: the relay said the host's game left its place (its
                               connection closed), this game's own connection up */
int ssNetSelfDown(void); /* this game's own connection is down now (reconnecting): the others aren't gone */
/* resuming a session after this game closed (online_resume_pc.c): Info, what keeps this session's place now
   (0 when not on); Set, the next ssNetBegin takes it (its session id, the relay's ticket, a joining game's
   place, a host's players' ids by place: peers, SS_PLAYERS - 1 of them, or NULL) */
typedef struct SsNetResume {
    int host, room, port, asPeer;
    uint64_t nonce;
    char where[128]; /* the room's whole code (8 characters), or the host's address; a host by address "" */
    char ticket[48];
    uint64_t peers[SS_PLAYERS - 1];
    unsigned hostN; /* the room's host's number as last heard (0: a relay from before 0.7.1, or by address) */
} SsNetResume;
int ssNetResumeInfo(SsNetResume* r);
void ssNetResumeSet(uint64_t nonce, const char* ticket, int asPeer, const uint64_t* peers);
/* the host hand-off (statesync_handoff_pc.inc): Hold 1, a room's relay connection is never opened again by
   itself once it closes (another game may be taking this game's place with its ticket); Closed: 0 still open
   (or not held), 1 it closed, 2 the relay said another game took the place ("Replaced"); ListName: the name this
   game's room is listed under ("" none) */
void ssNetHandoffHold(int on);
int ssNetHandoffClosed(void);
unsigned ssNetReplaced(void);
const char* ssNetListName(void);
/* a player said they stepped away (a phone's app in the background) and hasn't said they're back (the
   game's side, statesync_coop_pc.inc): a shared battle plays their units at once */
int ssPlayerAway(int player);
unsigned long long ssPlayerStillMs(void); /* how long this computer's player hasn't touched the controller */
void ssPlayerIdle(void);                  /* they left a battle's menu standing: away until their next press */
/* tests ($TTYD_SYNC_BACKGROUND_AT=b<step>:...): a shared battle reached that step (statesync_battle_pc.c) */
void ssLifecycleBattleStep(unsigned step);
/* <user>/online_resume.txt (online_resume_pc.c): the session this game is in, written whole (a temporary
   file, then renamed over the last) while it plays, gone on a Leave. Read: 1 when there and written within
   the last 15 minutes ($TTYD_SYNC_RESUME_MAX=<seconds>, tests) */
typedef struct SsResumeFile {
    SsNetResume net;
    int watch;                    /* it joined to watch */
    int player, seat;             /* this game's player number and seat (0 none) */
    char hostName[SS_NAME];       /* the room's host's name (UTF-8) */
    int lastSeat[SS_PLAYERS + 1]; /* a host's: each player's seat (theirs again when they come back) */
    int hostSeat;                 /* a host's own seat while a guest played Mario (0) */
    long long at;                 /* written (seconds since 1970) */
    int succ;                     /* a host's: a guest was named to host on after it (succession): written every
                                     2 s meanwhile, so "at" says when it went */
} SsResumeFile;
int ssResumeRead(SsResumeFile* r);
void ssResumeWrite(const SsResumeFile* r);
void ssResumeDelete(void);
long long ssResumeNow(void);  /* seconds since 1970 (the file's clock) */
long long ssResumeMaxS(void); /* how long after it was written a session is offered (15 minutes) */
/* the game side's (statesync_pc.c); from: the player it came from (forwarded ones: their origin) */
void ssOnSession(int player, int fresh); /* a session with that player's game (again) */
void ssOnMessage(int from, int type, const uint8_t* p, size_t n);
void ssOnRel(int from, int type, const uint8_t* p, size_t n);
int ssWatchChosen(void); /* the next join watches (the menu's choice or $TTYD_SYNC_WATCH) */
/* a map's name from another game (NUL within cap), fit to warp to or load: a map of this game's world */
int ssMapNameOk(const char* s, size_t cap);

/* the room's enemies and objects (statesync_room_pc.c) */
void ssRoomFrame(unsigned frame, int peerHere, int iOwn);
void ssRoomMessage(int type, const uint8_t* p, size_t n);
void ssRoomRel(int from, int type, const uint8_t* p, size_t n);
/* SS_R_ROOM_ASK from a guest, SS_R_ROOM_STATE from the host */
void ssRoomAskRel(int from, const uint8_t* p, size_t n);
void ssRoomStateRel(const uint8_t* p, size_t n);
/* the others' news (the progress's, the room's) that came waits here still, for a battle's or a scene's end */
int ssNewsWaiting(void);
void ssRoomReset(void);
void ssRoomStop(void); /* the mode off: the room's NPCs this game's own again */
/* The enemies' defeat records (FieldBattleData.deadInfo) and when the enemies come back (docs/STATE_SYNC.md "When
 * enemies come back"). database.c's setupDataBase, as a map loads, after it put the map's record first: whether
 * the map keeps records (recordMap) and the game's own rule now (2 the area changed: every record forgotten; 1 all
 * but this map's and the one before it forgotten; 0 none). This game's own list of the records it keeps follows
 * that rule always. Online with others it returns 1 and the game's own forgetting is skipped: the map's record
 * is kept if this game's own rule keeps it or another player's keeps it by theirs (every game tells the others
 * its list, SS_R_DEAD_HELD); else it's forgotten (its enemies back) here and, told, in every game. 0: the game's
 * own rule, as alone. */
int portDefeatsMapLoad(const char* mapName, int recordMap, int rule);
/* the whole table put another way (a save loaded, a game over's forgetting): this game's own list from it */
void portDefeatsTableSet(void);
/* this game's list to the others (a session new, someone new in the room: statesync_pc.c) */
void ssRoomHeldSend(void);
/* SS_R_DEAD_HELD from player `from` */
void ssRoomHeldRel(int from, const uint8_t* p, size_t n);
/* player p (not this game's) in this online room now: the host's roster's "in" */
int ssPlayerIn(int p);
/* the desyncs found and healed in this session (the rooms', for the logs' "desync:" line at the end) */
void ssRoomDesyncCounts(unsigned* found, unsigned* healed, unsigned* unhealed);
/* Tests: $TTYD_SYNC_CORRUPT=<kind>[:<arg>]@<when>[,...] puts this game's own shared state wrong on purpose,
 * unsaid, so the other games' digests must find it and heal it (statesync_room_pc.c, statesync_pc.c,
 * statesync_battle_pc.c). <when> is the session's frame (a battle's: its step). Kinds: mobj_gone:<name>,
 * item_gone:<name> (deleted here, its word to the others lost), npc_dead:<name or "enemy"> (defeated here,
 * unsaid), mask_clear (this room's defeats record forgotten here), item_add:<id> (an item in the pouch the
 * others never hear of), area_flag:<n> (an area flag flipped here alone), stage (a shared battle's stage
 * state and turn count put wrong here). 1 once, the first time it's asked at or after its moment: arg gets
 * what follows the colon ("" none). */
int ssCorruptDue(const char* kind, unsigned when, char* arg, size_t cap);

/* the ghost (statesync_ghost_pc.c) */
typedef struct SsGhostPose {
    float x, y, z, dir;
    char model[24];
    char anim[32];
    int chr;     /* the player's Play as pick (port/luigi.h; 0 Mario) */
    int costume; /* the player's costume (portCostumeCurrent: 0 none) */
    int pm64;    /* the partner's: the Paper Mario 64 partner in its place (port/pm64.h), 0 none; a co-op host's
                    follower or companion: its look, a Pixl too (PORT_LOOK_PIXL + i, port/spm.h) or one of Luigi's
                    partners (PORT_LOOK_LUIGI + f, port/superluigi.h; the partner out with a player wearing him needs
                    none: the place's model is his then, its name in model) */
} SsGhostPose;
/* other: which other player (0..SS_PLAYERS-2, the statesync_pc.c's order); which: 0 the player,
   1 the partner, 2 Brothers mode's Luigi */
void ssGhostDraw(int other, int which, const SsGhostPose* pose);
void ssGhostHide(int other, int which); /* other -1: every one; which -1: all */
/* tests ($TTYD_LOOK_CHECK=1): a character as this screen shows it, once a frame (who: the caller's own number,
   0..PORT_LOOK_WHO-1): where it is, the way its paper faces (a display direction: 90..270 left), its pose. A
   "look: BAD:" log line (ssLog) when the pose doesn't fit what it does: walking in place or in steps, standing
   while it slides along, facing away from where it walks (statesync_ghost_pc.c); 2: a line every frame */
#define PORT_LOOK_WHO 40
void portLookCheck(int who, const char* name, float x, float y, float z, float dir, const char* anim);
/* $TTYD_LOOK_CHECK=3: the above, and what the online recorder counts (port/net_feel_core.h's numbers of characters and
   flags): every character another game moves, the room's NPCs too. "look: FEEL:pop", "hop" (standing in its walk),
   "correction", "throw-back" and "given-back" lines */
void portLookPlace(int id, float x, float y, float z, int flags, const char* anim);
void portLookFeel(int id, const char* kind, float units);
/* the other players' ghosts drawn see-through (the setting ghost_see_through: this player's own) */
int portStateSyncGhostSeeThrough(void);
void portStateSyncGhostSetSeeThrough(int on);

/* battles and scenes together (statesync_battle_pc.c) */
void ssBattleFrame(unsigned frame, int peerHere);
void ssBattleRel(int from, int type, const uint8_t* p, size_t n);
int ssBattleApplyPad(struct PADStatus* pads);
int ssRoomDefeatsTaken(void); /* statesync_room_pc.c: this file's defeats go as the host's world comes; 1: enter the room again */
/* Mario's keys held by the sync itself (a guest's own Mario, a watcher's): Hold takes them once, Give gives back only
   what Hold took (a room's arrival or a partner's move holding them is not the sync's to end); Frame, every frame */
void ssKeysHold(void);
void ssKeysGive(void);
void ssKeysFrame(void);
void ssCoopRoomAgain(void); /* a co-op guest: its copy of the room entered again, once that can be */
int ssCoopTogether(void); /* the room plays the adventure together: the host's game is the world (from the session's start) */
int ssBattleBusy(void);
int portStateSyncBattleFollow(uint32_t* id, int* watching); /* the follow lines: shared battle state, id */
int ssBattlePullArrive(const char* map, float* x, float* y, float* z); /* a scene's pull's place in map, 1 */
unsigned ssBattleStageDrifts(void); /* a shared battle's stage apart from player 1's at two steps in a row (healed) */
int ssBattleHeld(void);  /* a shared battle or scene asked for, under way or waiting (its player kept) */
void ssBattleStop(void); /* the mode off: a pull let go, a battle's sharing ended */
/* each game frame, on or off line: a battle taken from another game ends in the field (its script's
   field part, its own partner back) even when the session ended meanwhile */
void ssBattleFieldFrame(void);
/* that field part forgotten: it belonged to a file's field no longer there (a file loaded, the title) */
void ssBattleFieldForget(const char* why);
/* a session with that player (again): a new one with the battle's player ends a shared battle */
void ssBattleSession(int player, int fresh);
int ssKeysHeld(void); /* 1: one of what holds Mario's keys is the sync's own (statesync_party_pc.inc) */
int ssRoomOwnScene(void); /* a scene of this game's own plays here, by its own scripts (statesync_room_pc.c) */
int ssSceneOn(void); /* a scene of this game's own, the others pulled into it */
int ssSceneStarts(const uint8_t* p, size_t n); /* a scene's message (SS_R_SCENE): one that takes this game into it */
int ssHostsCross(void); /* another player's scene may take this game along, and this one's theirs (port/progress_share.h) */
int ssHostsRoom(void);  /* the room plays the host's world; a mode of this game's own may run on here for a moment yet */
int ssScenePulled(void); /* held in the other player's scene (layer 4) */ /* the progress diff paused (a shared battle's both games alike) */

/* what another player's game says now (statesync_pc.c); ssPeer: the one a shared battle or scene
   is with (a guest's: the host; the host's: a guest in its room) */
typedef struct SsPeer {
    int valid;
    char map[16];
    int seq;        /* their seqGetSeq() */
    int inBattle;
    int keysOff;    /* their Mario's keys are off (an event, a scene) */
    int paused;     /* their Start menu is up (1-99: its pages; the host's pauses the world) */
    unsigned char card[8]; /* their player's card (port/player_menu.h portPlayerMenuCard) */
    int owns;       /* they own their room's objects */
    unsigned roomFrames; /* frames they've been in that room */
    int watch;      /* they watch (portStateSyncWatcher) */
    uint32_t battleId; /* the shared battle they're player 1 of, 0 none */
    int modeFloor;     /* the Pit's (1000 + floor) or the Paper Tower's floor they're on (statesync_modes_pc.inc), 0 */
    int coop;          /* a co-op guest: it follows the host's world (statesync_coop_pc.inc) */
} SsPeer;
/* lists chosen from together (statesync_party_pc.inc; winmgr.c): each frame a list of the game's is up and takes the
   buttons: 1 as ever, 0 a guest chooses on their own screen (no button counts here), 2 chosen: it closes. Gone: a list
   freed */
struct WinMgrSelect;
int portStateSyncListFrame(struct WinMgrSelect* sel);
void portStateSyncListGone(const struct WinMgrSelect* sel);
/* a shop's prize list opened (1) or closed in this game: the guest it's for sees it too (evt_shop.c) */
void portStateSyncPrizeList(int open);
/* each frame a page only this game's screen has takes the buttons (a page an older guest's game can't show): the host's own controller works it though a guest plays Mario, and they are told */
void portStateSyncHostPage(const char* what);
/* a page of this game's, on the guests' screens too: called each frame it's up, with the few numbers it is drawn from
   (v[0] what must be there at once; the rest a few frames later at most). The buttons stay the host's game's, where a
   guest's come as Mario's. Closed there once it is no longer called. The board and the name's letters go to the guest who
   works them, the parlor's to everyone */
enum { SS_PAGE_BOARD = 1, SS_PAGE_NAME, SS_PAGE_SLOTS, SS_PAGE_RANK, SS_PAGE_RANK1, SS_PAGE_RANK2, SS_PAGE_TOKENS, SS_PAGE_COINS, SS_PAGE_GOT, SS_PAGE_FADE,
       SS_PAGES };
void portStateSyncPage(int page, const int v[5]);
/* ...and each page's copy on a guest, each frame it's up there (NULL: gone); 1 when it can be shown */
int portNameEntryCopy(const int* v); /* nameent.c: the name's letters */
int portNameEntryState(int v[5]);
int portItemGotState(int v[5]);   /* itemdrv.c: the "You got" box */
int portItemGotCopy(const int* v);
int portFadeShareState(int v[5]); /* fadedrv.c: a scene's fade */
int portFadeShareCopy(const int* v);
void portFadeShareEnd(void);
int portCoinWinState(int v[5]);   /* evt_window.c: the shops' count of coins, Shine Sprites or Star Pieces */
int portCoinWinCopy(const int* v);
int portTokensState(int v[5]);    /* evt_yuugijou.c: the parlor's count of Piantas */
int portTokensCopy(const int* v);
/* (Rogueport's own file's, portIraiCopy, portSlotsCopy and portRankCopy there: a room file's names are linked as
   rel_<area>__<name>, tools/port/rel_rename.py) */
int rel_gor__portIraiCopy(const int* v);     /* gor_irai.c: the Trouble Center's board */
int rel_gor__portSlotsCopy(const int* v);    /* gor_03.c: the Pianta Parlor's slot machines */
int rel_gor__portRankCopy(const int v[3][5]); /* evt_yuuranking.c: the parlor's ranking board */
/* evt_johoya.c: the informants' tales for a list of that type (17, 18), as this game reads them: how many (0: closed) */
int portJohoyaCopy(int type);
/* a guest's own game kept as it was when the host's world took its place (coop_save_pc.c): Keep a snapshot now (entrance:
   made inside a house), Kept/Unsaved ask for that card slot, Load goes back to it (0: none), Drop lets it go */
int portCoopOwnKeep(int slot, int unsaved, const char* entrance);
int portCoopOwnKept(int slot);
int portCoopOwnSlot(void);
int portCoopOwnUnsaved(int slot);
int portCoopOwnFileSelect(int slot);
void portCoopOwnFileSelectAfter(int slot);
int portCoopOwnLoad(int slot);
void portCoopOwnDrop(void);
void portCoopOwnReplaced(int slot);   /* cardmgr.c: the file select writes another save into that slot */
void portCoopOwnFileLoaded(int slot); /* a file is loaded, played as that slot */
int portStateSyncSaveHeld(void); /* cardmgr.c: 1 when this game mustn't save now (a co-op guest's) */
/* the host's world is gone from memory (a file loaded, the title): saves are the player's own again */
void portStateSyncHostWorldGone(const char* why);
/* a file loaded during a session (save_files.cpp): a session rule's value from the file kept as the player's
   own for after the session; 1 when the key is a held rule */
int portStateSyncRuleSetOwn(const char* key, int value);
/* a session rule held now (save_files.cpp's per-file settings): 1 with the player's own value in *own, 2 one
   the player never had a value of, 0 not held */
int portStateSyncRuleOwn(const char* key, int* own);
/* the session over but the host's world still in memory (save states, rewind refused) */
int portStateSyncHostWorld(void);
void ssCoopBonus(void);          /* statesync_battle_pc.c: the host gave a team bonus */
uint32_t ssBattleSharedId(void); /* this game's shared battle as its player 1 (under way), 0 none */
const SsPeer* ssPeer(void);
int ssBattlePeer(void);   /* that player's number */
int ssBattleLinked(void); /* linked to it */
const SsPeer* ssPeerOf(int player); /* any other player's (not playing with this game now: !valid) */
int ssPlayerHere(int player);       /* that player in this game's room, in the field */
/* The Pit's floors, the tower's and a run's share their maps' names: a room is the same one only on the same floor. The
   floor player p stands on (0 a room that has none); the one the sender of the reliable message being taken now stood on as
   it came; 1 when that floor isn't this player's */
int ssFloorOf(int player);
int ssRelFloor(void);
int ssFloorApart(int floor);
/* another player in this room nearer (on the ground's plane) to x, z than this game's Mario: 1 and
   where they are now */
int ssNearestOther(float x, float y, float z, float* ox, float* oy, float* oz);
/* npcdrv.c (an NPC's find checks) and evtmgr.c (an NPC's events): in a room this game owns with other
   players in it, an enemy sees Mario where the nearest player is, put back right after */
struct NpcEntry;
void portStateSyncNpcTargetBegin(struct NpcEntry* npc);
/* 1: this field NPC is held still here to follow the room owner's (its touch still starts a battle) */
int portStateSyncNpcFollowed(const struct NpcEntry* npc);
void portStateSyncNpcTargetEnd(void);
int portStateSyncNpcTargetSwapped(void); /* 1 between a Begin that moved Mario and its End */
/* a shared battle's message to the players in mask (bit p - 1: player p): the host's straight to
   each, a guest's through the host (which takes its own and passes the others on) */
void ssBattleSendTo(unsigned mask, int type, const void* p, size_t n);
/* second_player_pc.c: a shared battle's players 3 and 4's companions (a partner's follower form;
   players 0: none, the field's own again); the companion for a player who had partner `wanted`
   out (A's party's partner `partner` and the other companion `taken` not it); the player (0 to 3)
   who plays a battle's partner unit */
void portCoopBattleCompanions(int players, const int* forms);
int portCoopBattleCompanion(int wanted, int partner, int taken);
/* second_player_pc.c: the partner (a plain member, 1-7) player 3 or 4 walks in this game's field as their
   companion, 0 none (no companion, a lent one, the story's own follower); the companion (a follower form) a shared
   battle gave player 3 or 4, 0 none */
int portCoopFieldCompanion(int player);
int portCoopBattleCompanionOf(int player);
int portSecondPlayerPartnerOwner(const void* unit);
/* second_player_pc.c, the partner relay (a battle of three or four players, online or on one computer,
   docs/PLAYERS.md): the rule holds for a battle of that many players (not Brothers mode, Own partners or a versus
   fight); and the character (1 to 3: players 2, 3 and 4's) whose turn with the partner it is now, `ahead` turns on,
   by the battle's turn count (the same in every game: no message), 0 when no relay runs. Switch: on player 3's or
   4's turn the partner unit's command (wp, unit: BattleWork, BattleUnit) opens with their companion's kind to change
   to at no cost, 0 none; FieldPartner: the battle's end, Mario's partner (1-7) to give back, -1 the game's own;
   NoticeBattle: a notice over the picture that also shows in a battle (the relay's turns; made: already the game's
   text) */
int portCoopPartnerRelayRule(int players);
int portCoopPartnerRelay(int ahead);
int portCoopRelaySwitch(const void* wp, const void* unit);
int portCoopRelayFieldPartner(void);
void portCoopNoticeBattle(const char* text, int made);
void ssProgressRebase(void); /* this game's progress as it is now is the shadow's: nothing of it sent */
/* a co-op guest: its story flags and words changed for that many frames aren't sent (its script went past a fight
   the host's game fights or won: the host's flags are the world's; its digest asks for them if they differ) */
void ssProgressQuiet(unsigned frames);
int ssSameRoom(void);
/* a battle of this game's is the room's to share: linked, or the host of a room whose links are only down for now
   (the relay restarting): begun meanwhile, it is joined under way once they're back (c60-049/087) */
int ssBattleRoomHeld(void);
void ssLog(const char* fmt, ...);

#ifdef __cplusplus
}
#endif

#endif
