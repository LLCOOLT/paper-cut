/* The rest of the game for online_kept_test, as far as the link asks: nothing on, nothing linked, everyone let in. No
 * header of theirs here: only their names and what they answer. */
#include "port/online_switch.h"
#include "port/versions.h"

#include <stdlib.h>
#include <string.h>

#define NOTHING(name) \
    void name(void) { \
    }
#define ZERO(name) \
    int name(void) { \
        return 0; \
    }
#define WORDS(name, words) \
    const char* name(void) { \
        return words; \
    }

const PortVersionInfo* portVersionSelf(void) {
    static const PortVersionInfo kUs = {.version = "G8ME01", .id = "G8ME01", .label = "US", .shortName = "us"};
    return &kUs;
}
int portOnl(PortOnlPart part) {
    return part == PORT_ONL_ROUTE || part == PORT_ONL_NET;
}
int portFriendsProve(void) {
    return 1;
}
int portFriendsAdmit(void) {
    return 1;
}
/* the room's key, by two words */
int portPakeBeginAt(int link, int host, const char* secret, unsigned char* out, size_t cap, size_t* len) {
    (void)link, (void)host, (void)secret, (void)cap;
    memcpy(out, "pake1", 6);
    *len = 6;
    return 1;
}
int portPakeRoundOneAt(int link, const unsigned char* in, size_t len, unsigned char* out, size_t cap, size_t* n) {
    (void)link, (void)cap;
    memcpy(out, "pake2", 6);
    *n = 6;
    return len == 6 && memcmp(in, "pake1", 6) == 0;
}
int portPakeRoundTwoAt(int link, const unsigned char* in, size_t len) {
    (void)link;
    return len == 6 && memcmp(in, "pake2", 6) == 0;
}
int portStateSyncFieldCalm(void) {
    return 1;
}
int portStateSyncPlayerSmooth(void) {
    return -1;
}
int ttyd_rand(void) {
    return rand();
}

void* portNetFeel(void) {
    return NULL;
}
NOTHING(portCoopNotice)
NOTHING(portDirectFoundListed)
NOTHING(portDirectRoomBegin)
NOTHING(portGameplusDeclare)
NOTHING(portOnlineJoinBegin)
NOTHING(portOnlineJoinEnd)
NOTHING(portOnlineJoinStep)
NOTHING(portOnlineQualityRtt)
NOTHING(portOnlineStatusLogLine)
NOTHING(portSettingsApply)
NOTHING(portSettingsExtraForce)
NOTHING(portSettingsExtraSaveAs)
NOTHING(portSpmPixlDeclare)
NOTHING(portStallWait)
NOTHING(portSyncUnpackVersion)
NOTHING(portNetFeelPacket)
NOTHING(ssLookTrace)
NOTHING(ssOnMessage)
NOTHING(ssOnSession)
ZERO(pixlOwnMoves)
ZERO(pixlPlayChanged)
ZERO(portFriendsNeverList)
ZERO(portLuigiFriendsFit)
ZERO(portLuigiPartnersSetting)
ZERO(portPm64Linked)
ZERO(portSealBindingAt)
ZERO(portSettingsExtraRaw)
ZERO(portSettingsExtraToDefault)
ZERO(portSpmLinked)
ZERO(portStateSyncLinked)
ZERO(portSyncPackVersion)
ZERO(ssBattleMirrorNext)
ZERO(ssPlaceNewest)
ZERO(ssRoomStateNext)
ZERO(ssWatchChosen)
ZERO(ssWorldNext)
WORDS(portBuildVersion, "")
WORDS(portPm64OnlineToken, "")
WORDS(portSyncLowestVersion, "")
WORDS(portOnlineRelay, "wss://here")
const char* portOnlineRelayAt(int i) {
    return i == 0 ? "wss://here" : NULL;
}
