/* Who's speaking's named people (port/src/common/who_speaks_people_pc.c) alone, as a library for
 * tools/port/who_speaks_check.py: the save's words, the messages and the settings are the test's. */
#include "../../port/src/common/who_speaks_people_pc.c"

#if defined(__ELF__) || defined(__APPLE__)
#define EXPORT __attribute__((visibility("default")))
#else
#undef __declspec /* (the prefix header takes the console compiler's out) */
#define EXPORT __declspec(dllexport)
#endif

static unsigned char sFlags[8192];
static int sStory;
static char sTag[4][64];
static const char* sTagText[4];
static GlobalWork sGp;
GlobalWork* gp = &sGp;

s32 swGet(s32 id) {
    return id >= 0 && id < 8192 ? sFlags[id] : 0;
}
void swSet(s32 id) {
    sFlags[id] = 1;
}
int swStoryPeek(void) {
    return sStory;
}
const char* msgSearch(const char* tag) {
    if (tag == NULL) {
        return "No messages";
    }
    for (int i = 0; i < 4; i++) {
        if (sTagText[i] != NULL && strcmp(sTag[i], tag) == 0) {
            return sTagText[i];
        }
    }
    return "battle unit's name";
}
int* portSettingsDeclare(const char* key, int def, int lo, int hi) {
    static int v;
    (void)key, (void)lo, (void)hi;
    v = def;
    return &v;
}
const char* portTrGame(const char* english) {
    return english;
}

EXPORT void testNew(int story) {
    memset(sFlags, 0, sizeof(sFlags));
    sStory = story;
}
EXPORT void testFlag(int id) {
    sFlags[id] = 1;
}
EXPORT void testText(int i, const char* tag, const char* text) {
    snprintf(sTag[i], sizeof(sTag[i]), "%s", tag);
    sTagText[i] = text;
}
EXPORT void testHear(const char* text, int lang) {
    portWhoPeopleHeard(text, lang);
}
EXPORT int testHeard(int id, int lang) {
    return heard(id, lang);
}
EXPORT const char* testName(int id, int lang) {
    return nameOf(id, lang);
}
EXPORT int testPeople(void) {
    return PEOPLE;
}
EXPORT int testKnownBy(int i, int out[4]) {
    if (i < 0 || i >= (int)(sizeof(kKnownBy) / sizeof(kKnownBy[0]))) {
        return 0;
    }
    out[0] = kKnownBy[i].person;
    out[1] = kKnownBy[i].langs;
    out[2] = kKnownBy[i].storyFrom;
    out[3] = kKnownBy[i].flag;
    return 1;
}
EXPORT int testTrouble(int i, int out[2]) {
    if (i < 0 || i >= (int)(sizeof(kTroubles) / sizeof(kTroubles[0]))) {
        return 0;
    }
    out[0] = kTroubles[i].person;
    out[1] = kTroubles[i].trouble;
    return 1;
}
