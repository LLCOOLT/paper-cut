/* ap_items_test (items_test.cpp): the rest of the game, which the client and the game's side of it ask in the test's
 * frames and get nothing from. No header here: only the names count. */
#include <stdarg.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

/* texts as they are */
const char* portTr(const char* text) { return text; }
const char* portTrGame(const char* text) { return text; }
const char* portUiGameTextMade(const char* text) { return text; }
const char* portTrf(const char* format, ...) {
    static char out[512];
    va_list args;
    va_start(args, format);
    vsnprintf(out, sizeof(out), format, args);
    va_end(args);
    return out;
}
void portTextForGame(const char* in, char* out, size_t size) { snprintf(out, size, "%s", in); }
void portTextFromGame(const char* in, char* out, size_t size) { snprintf(out, size, "%s", in); }
void portPauseWrapCols(const char* in, char* out, size_t size, int cols) {
    (void)cols;
    snprintf(out, size, "%s", in);
}
void portCompanionUtf8(const char* in, char* out, int size, int lines) {
    (void)lines;
    snprintf(out, (size_t)size, "%s", in);
}

/* files (gPortTestHeld: another program holds the one read whole, until it has been read: port/file_write.h) */
int gPortTestHeld;
static int sKept;
FILE* portFopenSoon(const char* path, const char* mode) { return gPortTestHeld ? NULL : fopen(path, mode); }
FILE* portKeptOpen(const char* path, const char* mode, int* read) {
    sKept = gPortTestHeld;
    *read = !gPortTestHeld;
    return gPortTestHeld ? NULL : fopen(path, mode);
}
int portKeptHeld(const char* path) { return path == NULL || sKept; }

/* the user folder, as portApInit is given it */
const char* portSettingsUserPath(void) { return "."; }

/* on, or a size */
int portLabOn(const char* key) { return key != NULL; }
int portHeldItemBase(void) { return 10; }
int portCoinCap(void) { return 999; }

/* tables */
double itemDataTable[0x4000];
unsigned portGcLowMem[0x4000];
void* yuwp;
void* bdsw;
int gPortCompanionMenu;
#define MOVE(name) double partyWeapon_##name[64];
MOVE(ChristineKiss)
MOVE(ChristineRenzokuAttack)
MOVE(ChuchurinaItemSteal)
MOVE(ChuchurinaKiss)
MOVE(ChuchurinaMadowaseAttack)
MOVE(ClaudaBreathAttack)
MOVE(ClaudaKumogakureAttack)
MOVE(ClaudaPredationAttack)
MOVE(NokotarouKouraGuard)
MOVE(NokotarouSyubibinKoura)
MOVE(NokotarouTsuranukiKoura)
MOVE(SandersCounterSet)
MOVE(SandersSuperBombAttack)
MOVE(SandersTimeBombSet)
MOVE(VivianCharmKissAttack)
MOVE(VivianMagicalPowder)
MOVE(VivianShadowGuard)
MOVE(YoshiCallGuard)
MOVE(YoshiEggAttack_Minimini)
MOVE(YoshiNomikomi_Shot)

/* no text */
#define TEXT(name) \
    const char* name(void) { return ""; }
TEXT(portMoveItemsName)
TEXT(portMoveItemsPartner)
TEXT(portOpenFileSeed)
TEXT(portPm64PartnerName)
TEXT(portRandoActive)
TEXT(portSlFriendName)

/* who joined */
int gameJoined;
void portSpmPixlPlaceGiven(int host) { (void)host; }
int partyJoin(int partner) {
    gameJoined |= 1 << partner;
    return 1;
}
int portOpenPartnerIn(int partner) { return gameJoined >> partner & 1; }

/* nothing, no, none */
#define NONE(name) \
    long long name(void) { return 0; }
NONE(DVDClose)
NONE(DVDOpen)
NONE(DVDReadPrio)
NONE(badgeShop_add)
NONE(evtGetValue)
NONE(marioGetParty)
NONE(msgSearch)
NONE(partyChkJoin)
NONE(portAchievementCounterAdd)
NONE(portApFileAsk)
NONE(portApFileAskClose)
NONE(portApVerifyTargets)
NONE(portBadgeComboWearCheck)
NONE(portBadgeEquippedGrants)
NONE(portBrothersHealMario)
NONE(portCodeKnobs)
NONE(portCompanionTap)
NONE(portFullrunGotItem)
NONE(portItemIsBadge)
NONE(portItemIsHeld)
NONE(portItemNameText)
NONE(portLegendRank)
NONE(portLevelCoinsKept)
NONE(portLuigiCanJoin)
NONE(portLuigiChallengeLiftBp)
NONE(portLuigiChallengeLiftCosts)
NONE(portMemberHookMaxHp)
NONE(portMemberOfLuigi)
NONE(portMemberSetJoined)
NONE(portMobjGetWork)
NONE(portModeSetLocked)
NONE(portModsCount)
NONE(portModsGet)
NONE(portModsSetHostFile)
NONE(portMoveItemsKnown)
NONE(portMoveItemsLearn)
NONE(portMoveItemsMark)
NONE(portMsgAdd)
NONE(portOpenApStamp)
NONE(portOpenAreaLinked)
NONE(portOpenGetItem)
NONE(portOpenPlaceFound)
NONE(portOpenPrepareItems)
NONE(portOpenStarStone)
NONE(portOpenStorySet)
NONE(portRandoApModFound)
NONE(portRandoApplySound)
NONE(portRandoBoot)
NONE(portRandoImportanceNotice)
NONE(portRandoPoolDazzle)
NONE(portRandoPoolGetItem)
NONE(portRandoPoolIdle)
NONE(portRandoPoolKinds)
NONE(portRandoPoolLuigiWaits)
NONE(portRandoPoolPm64Gates)
NONE(portRandoPoolRun)
NONE(portRandoPoolRunDazzle)
NONE(portRemakePipeOpen)
NONE(portReplayActive)
NONE(portSaveFilesRunApSeed)
NONE(portSaveFilesRunBoot)
NONE(portSettingsExtraForce)
NONE(portSettingsExtraHeld)
NONE(portSettingsExtraHoldRun)
NONE(portSettingsExtraSaveAs)
NONE(portSettingsFind)
NONE(portSparkOnceEntry)
NONE(portStatShown)
NONE(portStateSyncCoopGuest)
NONE(portStateSyncOn)
NONE(portStatusWinCoinFull)
NONE(portStoryLineKeeps)
NONE(portTroubleFocus)
NONE(qqsort)
