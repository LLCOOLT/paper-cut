#ifndef PORT_FRIENDS_CORE_H
#define PORT_FRIENDS_CORE_H

/* Friends in online play: the core (port/src/common/friends_core_pc.c). The list on this device, making a friend,
 * knowing one again, the pair's own room code, mute, the closed door, and "Play with Kylie" as a small state machine.
 * It sends nothing, opens no room and draws nothing: friends_pc.c connects it to the link and the menus. One thread
 * (the game's) uses it. Portable C, no game header.
 *
 * ---- What feeds what (names from the build plan's section 4 and the friends design) ----
 *   FcMsg                    M_FRIEND (70), one a message: its step, then its two 16-byte fields, a and b. The steps are
 *                            FC_ASK, FC_YES, FC_DONE, FC_PROOF, as the plan names them, 1 to 4 in that order. a and b mean
 *                            what "Making a friend" and "Knowing a friend again" below say (YES: a and b; DONE: a), and
 *                            PROOF crosses many times: 17 messages each way at the start of a link. The core uses no
 *                            number for an ask: the two halves say which one it is
 *   FcLinkInfo.able          ssNetAbil(player) & SS_ABIL_FRIEND
 *   FcLinkInfo.host          1 when this game hosts the room
 *   FcLinkInfo.session       the other game's session number (Hello.nonce); also portFcDoor*'s and portFcMute*'s
 *   FcLinkInfo.room          the room's code, 8 characters without the dash
 *   FcLinkInfo.binding       32 bytes only the two ends of this sealed link have. online_seal_pc.c must give them: one
 *                            more HKDF of the J-PAKE secret in portPakeRoundTwoAt, label "friends link", the same at
 *                            both ends. All 0 (a session by address, which isn't sealed) and no friend can be made or
 *                            proved. Don't fill it with the room code or a session number: see "In the middle".
 *   FcLinkInfo.pair          the friend's id when the room was opened or joined as "Play with <friend>", else 0
 *   FcLinkInfo.name          portStateSyncPlayerName(player)
 *   portFcMayFollow          portFriendsProve: may this guest follow this host yet
 *   portFcDoorAdmit          portFriendsAdmit: may this newcomer in; FC_DOOR_SHUT is answered with 0.7.0's "removed"
 *   portFcMuted              asked once where emotes, phrases, pings, letters and calls come in
 *   portFcNeverList          asked by portStateSyncListAs and the relay's "&list=": a friends' room is never listed
 * Only between a host and a player (they share a sealed key); players 3 and 4 add each other when one of them hosts.
 *
 * ---- Making a friend ----
 *   ASK   a: the asker's 16 random bytes ("half")
 *   YES   a: the other's half; b: a check made with the secret of both halves
 *   DONE  a: the asker's check
 *   secret = HKDF(both halves, the smaller first). Two asks that cross count as two yeses. No answer and "Not now" look
 *   the same. An ask taken back and made again has a new half: the newest counts, and a yes given in that meeting holds
 *   for it. An ask to a player who turns out to be in the list already is dropped before it goes out.
 *   Everything is on the disk before the message that relies on it goes out, so a link cut after any message leaves an
 *   entry that finishes by itself at the next meeting in any sealed room: the two know each other by the halves, never
 *   by the name.
 *
 * ---- Knowing a friend again (PROOF) ----
 *   Each side sends 16 fresh random bytes, then a full set of 32 tags, one for each entry and random ones for the rest,
 *   so nobody can count somebody's friends. A tag is an HMAC under the sender's own half over both fresh numbers, who
 *   hosts, the binding and the room. In a pair room the guest follows the host only when that friend is proved.
 *
 * ---- What others can and can't do ----
 *   Knows the pair's room code (a third friend, a screenshot):
 *     can open or join that room until the code is given up (remove the friend and add them again);
 *     can't pass for the friend: the guest doesn't follow them, and a host sees who isn't proved.
 *   Knows a name, or takes it: gets nothing. Names are never compared to decide who someone is.
 *   Has an old message, or all of them: the fresh numbers, the binding and the direction are in every check, so none works
 *     again, in another room, or sent back to its sender. The halves cross only inside the sealed link.
 *   Runs or reads the relay: sees the room half of the code, the same one each time a pair plays, so it can tell the same
 *     pair is back (an address does that too). It can't work out the secret half or a friend's secret.
 *   In the middle (knows the code and runs a relay of its own): could agree a key with each side and pass messages along.
 *     The binding stops that, as the two links have different keys. While two people make friends for the first time
 *     nothing can: anyone they gave the code to could be in between. The secret then is only as good as that room.
 *   Is the friend: can give the secret away, or play on two devices. Remove ends it on this device at once.
 *   Can read this device's files: has every secret in the list. It isn't encrypted: a key beside it would add nothing.
 *   Sends rubbish: dropped and counted. After FC_BAD_MAX of them nothing more is heard from that link.
 *   The code's secret half is only 4 characters (about 20 bits), as in every room; the relay's limits slow down guessing.
 *
 * ---- The file ----
 *   <user>/friends_private/friends.txt and, beside it, .prev (a copy), .tmp and .damaged. All of it holds secrets, so the
 *   folder is the unit: leave FC_DIR out of Android's backups (all four XML files, <exclude domain="file"
 *   path="friends_private/" />), the app's own backup zip (AppData.java, skipInBackup), save sync and reports.
 *   portFcPrivatePath says whether a path is in it. The log gets ids and states, never a name, a code or a secret.
 *   friends.txt in the user folder itself is 0.7.0's list of people met: another file, not touched here. */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define FC_DIR "friends_private"
#define FC_MAX 32      /* entries, friends and unfinished ones together */
#define FC_ASKED_MAX 8 /* of them, asks nobody answered yet: the oldest makes room */
#define FC_LINKS 3     /* a host's guests; a guest's host is link 0 */
#define FC_NAME 32     /* SS_NAME */
#define FC_CODE 8      /* PORT_ONLINE_CODE_LENGTH */
#define FC_HALF 16
#define FC_BINDING 32
#define FC_BAD_MAX 16
#define FC_SESSIONS 32
#define FC_PATH 1024

enum { FC_ASK = 1,
       FC_YES,
       FC_DONE,
       FC_PROOF };

typedef struct {
    uint8_t step;
    uint8_t a[FC_HALF], b[FC_HALF];
} FcMsg;

/* an entry: asked (they never answered), pending (both said yes, not known to have arrived: "Not finished: play once
   by code"), friend */
enum { FC_NONE,
       FC_ASKED,
       FC_PENDING,
       FC_FRIEND };

typedef struct {
    uint32_t id; /* never 0; for this run */
    uint8_t state, muted;
    uint32_t seq;      /* the higher, the later played with (no clock in it) */
    int64_t last;      /* unix time last played with, for showing only */
    uint32_t replaces; /* the entry this one takes the place of once it's a friend, 0 none */
    uint64_t asked;    /* the session number asked, for this run (not in the file) */
    uint8_t mine[FC_HALF], theirs[FC_HALF];
    char name[FC_NAME];
} FcRow;

typedef struct {
    int host, able;
    uint64_t session;
    const char* room;
    const uint8_t* binding;
    uint32_t pair;
    const char* name;
} FcLinkInfo;

typedef struct {
    uint8_t open, host, able, sealed, deaf, haveTheirs, sentNonce, met, followed;
    uint8_t needTags, needAsk, needYes, needDone, question, refused;
    uint8_t dropped; /* an entry of this meeting was removed: words about it are still under way */
    uint8_t tagAt, tagSets, tagsSeen, nonceTries, askTries, yesTries, doneTries, asks, bad;
    uint16_t heard;
    uint32_t pair, proved, askId, yesId;
    uint32_t played;                                /* the entry portFcPlayed counted this meeting for */
    uint32_t age, nonceAge, askAge, yesAge, waited; /* ms */
    uint32_t expectGen;
    uint64_t session;
    uint8_t binding[FC_BINDING], nonce[FC_HALF], theirNonce[FC_HALF], padKey[FC_HALF], theirAsk[FC_HALF];
    uint8_t seen[FC_MAX / 2][FC_HALF];
    uint8_t expect[FC_MAX][FC_HALF];
    char room[FC_CODE + 1], name[FC_NAME];
} FcLink;

/* the file as found: none yet, whole, read from its copy, parts of it saved, or one not to write over (it can't be
   read now, tried again; or a newer Paper Cut's) */
enum { FC_FILE_NEW,
       FC_FILE_WHOLE,
       FC_FILE_COPY,
       FC_FILE_PARTS,
       FC_FILE_BLOCKED,
       FC_FILE_NEWER };

typedef struct {
    FcRow row[FC_MAX];
    int rows;
    uint32_t nextId, nextSeq, gen;
    char dir[FC_PATH];
    int file, dirty, opened;
    uint32_t saveAge, nameAge;
    int nameLate; /* a friend's new name isn't on the disk yet: with the next write, or within 10 minutes */
    uint64_t clock;
    FcLink link[FC_LINKS];
    uint64_t muted[FC_SESSIONS];    /* players who aren't friends, for this run */
    uint64_t declined[FC_SESSIONS]; /* "Not now" to them, for this run */
    int mutedAt, declinedAt;
    int doorShut;
    uint64_t known[FC_SESSIONS], removed[FC_SESSIONS];
    int knownAt, removedAt;
} FcCore;

/* why something didn't happen */
enum {
    FC_OK,
    FC_E_CRYPTO,  /* this build has no cryptography or no randomness */
    FC_E_LINK,    /* no sealed link there */
    FC_E_OLD,     /* their game can't make friends (0.7.0) */
    FC_E_ALREADY, /* friends already */
    FC_E_FULL,    /* the list is full: nobody is ever dropped for a new one */
    FC_E_FILE,    /* it can't be saved now, so nothing was begun */
    FC_E_NONE     /* no such entry, or no question */
};

/* the list read from userDir (made there when first written) */
int portFcOpen(FcCore* c, const char* userDir); /* FC_FILE_* */
void portFcClose(FcCore* c);                    /* saved if it must be, then wiped */
/* each frame: nowMs any clock that counts milliseconds; one that jumps does no harm */
void portFcTick(FcCore* c, uint64_t nowMs);
int portFcSaved(const FcCore* c); /* 0: a change isn't on the disk yet (tried again every 5 s) */

/* the list, latest first: the i-th, NULL past the end. For showing; the halves in it go nowhere else */
const FcRow* portFcAt(const FcCore* c, int i);
const FcRow* portFcGet(const FcCore* c, uint32_t id);
/* gone, with its secret. FC_E_FILE: gone here, not yet on the disk */
int portFcRemove(FcCore* c, uint32_t id);
/* a friend of this name besides `except`, 0 none: to ask "Is this the same Kylie?" (the answer goes in `replaces`).
   Never done without asking: anyone can take a name */
uint32_t portFcSameName(const FcCore* c, const char* name, uint32_t except);

/* a link is up (its hello heard) / gone. Opening it again starts the meeting anew */
int portFcLinkOpen(FcCore* c, int link, const FcLinkInfo* info);
void portFcLinkClose(FcCore* c, int link);
/* a message came in / the next to send: 1 there is one (ask until 0, or one a frame) */
void portFcHear(FcCore* c, int link, const FcMsg* m);
int portFcNext(FcCore* c, int link, FcMsg* out);

/* the button "Add as friend". When they asked already it's the yes. FC_OK: it's on its way */
int portFcAsk(FcCore* c, int link, uint32_t replaces);
int portFcQuestion(const FcCore* c, int link); /* 1: they asked, not answered yet */
int portFcAnswer(FcCore* c, int link, int yes, uint32_t replaces);
/* who's on that link: the entry proved, 0 nobody known. A heart is shown for state FC_FRIEND only */
uint32_t portFcWho(const FcCore* c, int link);
/* playing together now (each frame or each second, for each of them): the name they use and the time are kept. It
   writes the file about every 10 minutes, whatever they do with their name */
void portFcPlayed(FcCore* c, int link, const char* name, int64_t unixTime);
/* in a pair room: 1 follow the host, 0 wait, -1 leave ("This isn't Kylie's room"). In any other room: 1 */
int portFcMayFollow(FcCore* c, int link);

/* the pair's room code (alt 1: the second, for when a stranger's room has the first's half). out: FC_CODE + 1.
   0: not a finished friend */
int portFcRoomCode(const FcCore* c, uint32_t id, int alt, char* out);
int portFcNeverList(const FcCore* c, const char* code); /* 1: it's a pair's code (dash or not) */

/* a player muted: a proved friend for good (link's, or -1), anyone else for this run by session number */
void portFcMute(FcCore* c, int link, uint64_t session, int on);
int portFcMuted(const FcCore* c, int link, uint64_t session);

/* the host's door */
enum { FC_DOOR_OPEN,
       FC_DOOR_SHUT };
void portFcDoorNew(FcCore* c);                                /* a new room: open, nobody known */
/* this one plays here (each player let in). The last FC_SESSIONS are known, and always those with a link open, so open
   one for every player, 0.7.0's too */
void portFcDoorLetIn(FcCore* c, uint64_t session);
void portFcDoorRemove(FcCore* c, uint64_t session, int shut); /* removed; shut: and closed to new players */
void portFcDoorShut(FcCore* c, int shut);
int portFcDoorAdmit(const FcCore* c, uint64_t session);

/* a name for someone who never chose one: "Merry Kite". 0: no randomness ("Player") */
int portFcMadeUpName(char* out, size_t cap);
/* a name from outside, for showing: whole UTF-8 characters, no control or direction characters, no markup */
void portFcCleanName(const char* in, char* out, size_t cap);
int portFcPrivatePath(const char* path); /* 1: in the folder that no backup or report may take */

/* ---- "Play with Kylie" ----
 * One small machine above the link layer: it says what to do next, the caller says what happened. It never tries for
 * ever: what comes back to the player after a failure is always a question. The relay lets one host in a room, so two
 * who press at once end as one host and one guest. */
enum {
    FC_JOIN_IDLE,
    FC_JOIN_RESUME, /* with online_resume.txt's place in this room */
    FC_JOIN_GUEST,
    FC_JOIN_HOST,
    FC_JOIN_PROOF, /* linked: portFcMayFollow decides */
    FC_JOIN_IN,
    FC_JOIN_NOBODY,  /* "Kylie isn't there yet": Open the room / Wait */
    FC_JOIN_WAIT,    /* tries again after FC_WAIT_MS, once, then asks again */
    FC_JOIN_STRANGER /* "This isn't Kylie's room" */
};
enum { FC_DO_NOTHING,
       FC_DO_RESUME,
       FC_DO_JOIN,
       FC_DO_HOST,
       FC_DO_LEAVE };
enum {
    FC_EV_NO_HOST,    /* the relay: nobody hosts it */
    FC_EV_KEY_SILENT, /* a key round without an answer (KEY_WAIT_MS) */
    FC_EV_TAKEN,      /* the relay: someone hosts it already */
    FC_EV_OPENED,     /* this game hosts it */
    FC_EV_LINKED,     /* the host's hello is in */
    FC_EV_PROVED,
    FC_EV_NOT_THEM,
    FC_EV_FAILED, /* anything else that ended it */
    FC_EV_PRESS_OPEN,
    FC_EV_PRESS_WAIT,
    FC_EV_PRESS_CANCEL
};
#define FC_WAIT_MS 20000u
#define FC_TRY_MS 30000u /* a try with no word at all this long is over */

typedef struct {
    uint8_t state, silent, taken, todo, next;
    uint32_t age;
    uint64_t clock;
} FcJoin;

/* (a machine still at work isn't begun anew: FC_EV_PRESS_CANCEL, then portFcJoinTick until it gives FC_DO_NOTHING, or the
   room it had stays open) */
void portFcJoinBegin(FcJoin* j, int haveResume, uint64_t nowMs);
void portFcJoinEvent(FcJoin* j, int ev);
int portFcJoinTick(FcJoin* j, uint64_t nowMs); /* FC_DO_*, each given once. LEAVE comes before the next try */

#ifdef __cplusplus
}
#endif

#endif
