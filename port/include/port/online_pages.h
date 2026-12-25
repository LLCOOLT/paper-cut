#ifndef PORT_ONLINE_PAGES_H
#define PORT_ONLINE_PAGES_H
/* The Multiplayer page's lists and the way back out of them (pause_online_aurora.c, pause_online_pages.inc; tests:
 * tests/port/online_pages_test.c). Only what needs no game. */

/* the front, Invite online, Who's who, the dungeon master's commander; 0.6.0's hub lobbies (the hub, its emotes, its
   phrases), friends (the list, one of them, a letter to them), who takes the room (the hand-off) and Lua party modes
   (the modes, their last results) */
enum { SUB_MAIN, SUB_INVITE, SUB_SEATS, SUB_DM, SUB_RUSH, SUB_PLAYERS, SUB_RULES, SUB_HUB, SUB_HUB_EMOTES,
       SUB_HUB_SAYS, SUB_FRIENDS, SUB_FRIEND, SUB_HANDOFF, SUB_LUA, SUB_LUA_RESULTS, SUB_LETTER,
       SUB_OPTIONS, /* Online...'s More options...: the online options that were only on the Settings page */
       SUB_PALS, SUB_PAL, SUB_PERSON, SUB_SAME, /* friends, one of them, a player, "the same person?" */
       SUB_TEAM, SUB_PLAY, SUB_TOOLS, SUB_WAYS, SUB_NET, /* the short pages (pause_online_pages.inc) */
       SUB_COUNT };

/* the list a page is one of (a friend's page: the friends); SUB_MAIN: none */
static inline int portPageOwner(int sub) {
    switch (sub) {
        case SUB_LETTER:
            return SUB_FRIEND;
        case SUB_PAL:
        case SUB_FRIENDS: /* (Played before..., when friends are on) */
            return SUB_PALS;
        case SUB_PERSON:
            return SUB_PLAYERS;
        case SUB_SAME:
            return SUB_PERSON;
        case SUB_LUA_RESULTS:
            return SUB_LUA;
        case SUB_OPTIONS:
            return SUB_INVITE;
        case SUB_HUB_EMOTES:
        case SUB_HUB_SAYS:
            return SUB_HUB;
        case SUB_FRIEND:
            return SUB_FRIENDS;
        default:
            return SUB_MAIN;
    }
}

/* The pages open over the front, each once, the one shown last, with the row that opened it. B takes the last one off,
   so it always comes to the front, whatever the order they were opened in: no page is ever on the way twice. */
typedef struct PortPagePath {
    int n;
    struct {
        int sub, kind, arg; /* (kind -1: no row of the page before opened it) */
    } at[SUB_COUNT];
} PortPagePath;

static inline int portPathNow(const PortPagePath* p) {
    return p->n > 0 ? p->at[p->n - 1].sub : SUB_MAIN;
}

/* the page sub is shown now; from: the page whose row (kind, arg) opened it, -1 not known. One already on the way: back
   to it. A page left for the list it is one of (a player removed: Players) is off the way */
static inline void portPathTo(PortPagePath* p, int sub, int from, int kind, int arg) {
    int i;
    if (sub <= SUB_MAIN || sub >= SUB_COUNT) {
        p->n = 0;
        return;
    }
    for (i = 0; i < p->n && p->at[i].sub != sub; i++) {
    }
    if (i == p->n) {
        while (p->n > 0 && portPageOwner(portPathNow(p)) == sub) {
            p->n--;
        }
        i = p->n;
        p->at[i].sub = sub;
        p->at[i].kind = p->at[i].arg = -1;
    }
    p->n = i + 1;
    if (from >= 0 && from == (i > 0 ? p->at[i - 1].sub : SUB_MAIN)) {
        p->at[i].kind = kind;
        p->at[i].arg = arg;
    }
}

/* B: the page before, and its row that opened this one (-1 none) */
static inline int portPathBack(PortPagePath* p, int* kind, int* arg) {
    *kind = *arg = -1;
    if (p->n > 0) {
        p->n--;
        *kind = p->at[p->n].kind;
        *arg = p->at[p->n].arg;
    }
    return portPathNow(p);
}

#endif
