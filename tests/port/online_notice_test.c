/* Whose leaving a game is told of in the field (port/src/common/second_player_pc.c seenFrame): the host's, that a player
   left; a guest's, which knows of its own seat alone, nothing: he is the one who was away. Compiled and run by
   tests/port/online_files_check.py */
#include TREE_SOURCE

#include <string.h>

static int sFailed, sChecks;
#define CHECK(c, ...)            \
    do {                         \
        sChecks++;               \
        if (!(c)) {              \
            sFailed++;           \
            printf("FAIL ");     \
            printf(__VA_ARGS__); \
            printf("\n");        \
        }                        \
    } while (0)

static GlobalWork sSt;
GlobalWork* gp = &sSt;
static int sGuest, sSeat; /* this game: a guest; the seat that is taken (a host's guest's; a guest's own) */

int portStateSyncCoopGuest(void) {
    return sGuest;
}
int portStateSyncCoopLocalSeat(void) {
    return sGuest ? sSeat : 0;
}
int portStateSyncCoopHost(void) {
    return !sGuest;
}
int portStateSyncCoopSeatTaken(int seat) {
    return !sGuest && sSeat != 0 && (seat == 0 || seat == sSeat);
}
int portStateSyncOn(void) {
    return 1;
}
s32 marioChkKey(void) {
    return 1;
}
s32 marioChkCtrl(void) {
    return 1;
}
static MarioWork sMario;
MarioWork* marioGetPtr(void) {
    return &sMario;
}
/* (no controller but the game's own: nothing of the window's) */
PADStatus Pad[4];

static const char* frames(int n) {
    const char* said = NULL;
    while (n-- > 0) {
        sNotice.text = NULL;
        seenFrame();
        if (sNotice.text != NULL && strstr(sNotice.text, " left") != NULL) {
            said = sNotice.text;
        }
    }
    return said;
}

int main(void) {
    int seat;
    for (seat = 2; seat <= 4; seat++) {
        const char* said;
        /* the host: a guest comes in, plays, and is gone */
        sGuest = 0;
        sSeat = 0;
        frames(700);
        sSeat = seat;
        said = frames(700);
        CHECK(said == NULL, "seat %d, the host: \"%s\" as the player comes", seat, said);
        sSeat = 0;
        said = frames(3);
        CHECK(said != NULL && said[7] == '0' + seat, "seat %d, the host isn't told that the player left", seat);
        /* the guest: in, gone half a minute, in again, and his seat a moment later than he is */
        sGuest = 1;
        sSeat = seat;
        frames(700);
        sGuest = 0;
        sSeat = 0;
        said = frames(1800);
        CHECK(said == NULL, "seat %d, the guest who is out: \"%s\"", seat, said);
        sGuest = 1;
        sSeat = seat;
        frames(5);
        sSeat = 0;
        said = frames(20);
        CHECK(said == NULL, "seat %d, the guest who is back: \"%s\"", seat, said);
        sSeat = seat;
        said = frames(700);
        CHECK(said == NULL, "seat %d, the guest who has his seat again: \"%s\"", seat, said);
    }
    printf("online_notice_test: %d checks, %d failed\n", sChecks, sFailed);
    return sFailed != 0;
}
