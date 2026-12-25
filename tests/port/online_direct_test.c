/* online_direct_test: Direct connection as the player's choice (port/include/port/online_direct.h), with the settings' own
 * table (settings_extra.c): a player who never chose is Off, an earlier yes or no counts on, also from the files of earlier
 * releases, and which room is a friends' one. What the two games then tell each other: online_route_check.py --say. */
#include "../../port/src/common/settings_extra.c" /* its tables, reset per case */
#include "../../port/src/common/online_direct_pc.c"

#include <stdint.h>

static int sFailures;
#define CHECK(c, ...)                                                                                      \
    do {                                                                                                   \
        if (!(c)) {                                                                                        \
            printf("FAIL %s:%d: ", __FILE__, __LINE__);                                                    \
            printf(__VA_ARGS__);                                                                           \
            printf("\n");                                                                                  \
            sFailures++;                                                                                   \
        }                                                                                                  \
    } while (0)

/* the rest of the game, as far as the choice asks */
static int sListed, sShown, sRoomOn, sHostAbil;
void ssLog(const char* fmt, ...) {
    (void)fmt;
}
int ssNetRoom(void) {
    return sRoomOn;
}
unsigned ssNetAbil(int player) {
    (void)player;
    return sHostAbil ? 1u : 0u;
}
const char* ssNetListName(void) {
    return sListed ? "Tester" : "";
}
int portLanFindShowMine(void) {
    return sShown;
}
int portStateSyncOn(void) {
    return sRoomOn;
}
int portIceAvailable(void) {
    return 1;
}
const char* portSettingsUserPath(void) {
    return "online_direct_test_no_such_folder"; /* (nothing is written: rooms are known for this run only) */
}

/* settings.txt's lines read, in the order a start has them (the setting declared before or after) */
static void load(const char* const* lines, int declaredFirst) {
    int i;
    for (i = 0; i < sCount; i++) {
        if (strcmp(sExtra[i].key, "online_direct") == 0 || strcmp(sExtra[i].key, "online_direct_friends") == 0) {
            sExtra[i].value = sExtra[i].def;
        }
    }
    if (declaredFirst) {
        portDirectMode();
    }
    for (i = 0; lines[i] != NULL; i += 2) {
        portSettingsExtraSet(lines[i], lines[i + 1]);
    }
}

/* what the file would hold for that key: its value, or -1 left out */
static int written(const char* key) {
    int i, value;
    for (i = 0; i < portSettingsExtraCount(); i++) {
        if (strcmp(portSettingsExtraAt(i, &value), key) == 0) {
            return portSettingsExtraWritten(i) ? value : -1;
        }
    }
    return -1;
}

typedef struct Case {
    const char* what;
    const char* lines[8];
    int mode, all, friends; /* the choice read; what is written back */
} Case;

int main(int argc, char** argv) {
    static const Case kCases[] = {
        {"a new player", {NULL}, PORT_DIRECT_OFF, -1, -1},
        {"0.5.1 to 0.7.0, switched on", {"online_direct", "1", NULL}, PORT_DIRECT_ALL, 1, -1},
        {"0.7.0, off (never written)", {"camera_speed", "3", NULL}, PORT_DIRECT_OFF, -1, -1},
        {"0.7.0, off", {"online_direct", "0", NULL}, PORT_DIRECT_OFF, -1, -1},
        {"never answered", {"online_direct", "0", "online_direct_friends", "0", NULL}, PORT_DIRECT_OFF, -1, -1},
        {"answered yes", {"online_direct_friends", "1", NULL}, PORT_DIRECT_FRIENDS, -1, 1},
        {"answered no", {"online_direct_friends", "2", NULL}, PORT_DIRECT_OFF, -1, 2},
        {"All rooms chosen", {"online_direct", "1", "online_direct_friends", "1", NULL}, PORT_DIRECT_ALL, 1, 1},
        {"0.7.0's yes, and a no to friends' rooms", {"online_direct", "1", "online_direct_friends", "2", NULL}, PORT_DIRECT_ALL, 1, 2},
    };
    const int which = argc > 1 ? atoi(argv[1]) : -1;
    int i;
    if (which < 0) {
        /* (the setting's place is looked up once a run, as in the game: each case that reads its file first is a run) */
        char line[1200];
        for (i = 0; i < (int)(sizeof(kCases) / sizeof(kCases[0])); i++) {
            snprintf(line, sizeof(line), "\"%s\" %d", argv[0], i);
            CHECK(system(line) == 0, "%s", kCases[i].what);
        }
    } else {
        const Case* c = &kCases[which];
        load(c->lines, 0);
        CHECK(portDirectMode() == c->mode, "%s: %d, not %d", c->what, portDirectMode(), c->mode);
        CHECK(written("online_direct") == c->all && written("online_direct_friends") == c->friends,
              "%s: written back as %d and %d", c->what, written("online_direct"), written("online_direct_friends"));
        return sFailures != 0;
    }
    for (i = 0; i < (int)(sizeof(kCases) / sizeof(kCases[0])); i++) {
        load(kCases[i].lines, 1);
        CHECK(portDirectMode() == kCases[i].mode, "%s, declared first: %d", kCases[i].what, portDirectMode());
    }
    /* chosen in Settings */
    for (i = PORT_DIRECT_OFF; i <= PORT_DIRECT_ALL; i++) {
        portDirectModeSet(i);
        CHECK(portDirectMode() == i, "chosen %d, read %d", i, portDirectMode());
    }

    /* a host's room: a friends' one until a stranger could find it, then never again on this computer */
    sRoomOn = 1;
    portDirectRoomBegin(1, "AAAABBBB");
    portDirectFrame();
    CHECK(portDirectRoomPrivate() == 1, "a host's room by its code isn't a friends' room");
    sListed = 1;
    portDirectFrame();
    CHECK(portDirectRoomPrivate() == 0 && portDirectStrangers() == 1, "a listed room is a friends' room");
    sListed = 0;
    portDirectRoomBegin(1, "AAAACCCC");
    portDirectFrame();
    CHECK(portDirectRoomPrivate() == 0, "a room listed before is a friends' room again");
    portDirectRoomBegin(1, "DDDDEEEE");
    sShown = 1;
    portDirectFrame();
    CHECK(portDirectRoomPrivate() == 0, "a room shown on the network is a friends' room");
    sShown = 0;
    /* a player's: by the host's word, never before it, and never one found in a list */
    portDirectRoomBegin(0, "FFFFGGGG");
    CHECK(portDirectRoomPrivate() == 0, "a room is a friends' one before its host says so");
    portDirectHostSays(1);
    CHECK(portDirectRoomPrivate() == 1, "the host's word doesn't count");
    portDirectHostSays(0);
    CHECK(portDirectRoomPrivate() == 0, "the host's no doesn't count");
    portDirectHostSays(1);
    CHECK(portDirectRoomPrivate() == 0, "a room that was public is a friends' one again");
    portDirectFoundListed("HHHHJJJJ");
    portDirectRoomBegin(0, "HHHHJJJJ");
    portDirectHostSays(1);
    CHECK(portDirectRoomPrivate() == 0, "a room found in a list is a friends' one by its host's word");
    printf("online_direct_test: %s\n", sFailures != 0 ? "FAILED" : "ok");
    return sFailures != 0;
}
