/* clue_pages_test: the clue notebook asks for a clue's own pages where the text on the screen is the disc's English, and
 * for the whole message in any other text (port/src/common/clue_notebook_pc.c): it asked for the whole one always,
 * Merlon's omen with all his talk around it. Run by CTest. */
#include "../../port/src/common/clue_notebook_pc.c"

static GlobalWork sWork;
static PouchData sPouch;
static const char* sDir;
static int sTranslated, sFirst, sLast, sBad;

/* what clue_notebook_pc.c names */
GlobalWork* gp = &sWork;
PouchData* pouchGetPtr(void) {
    return &sPouch;
}
const char* portTextLanguageDir(void) {
    return sDir;
}
const PortTranslationInfo* portTranslationActive(void) {
    return sTranslated ? (const PortTranslationInfo*)&sWork : NULL;
}
int portMapMessagePages(const char* file, const char* tag, int first, int last, char* out, int size) {
    (void)file;
    (void)tag;
    sFirst = first;
    sLast = last;
    return snprintf(out, (size_t)size, "%d to %d", first, last);
}
int* portSettingsDeclare(const char* key, int value, int min, int max) {
    static int sOn = 1;
    return key != NULL && value >= min && value <= max ? &sOn : NULL;
}
BOOL swGet(s32 index) {
    return index >= 0;
}
void swSet(s32 index) {
    (void)index;
}
void portDiscover(const char* key) {
    (void)key;
}

static void check(const char* what, int language, const char* dir, int translated, int cut) {
    char text[64];
    sWork.language = language;
    sDir = dir;
    sTranslated = translated;
    portClueText(0, text, (int)sizeof(text));
    if (strcmp(text, cut ? "2 to 3" : "0 to -1") != 0) {
        printf("FAIL: %s: pages %s\n", what, text);
        sBad++;
    }
}

int main(void) {
    check("Japanese text", 0, NULL, 0, 0);
    check("English text", 1, NULL, 0, 1);
    check("the American game with the European disc's German", 1, "DE", 0, 0);
    check("English again", 1, NULL, 0, 1);
    check("a player's translation", 1, NULL, 1, 0);
    check("the European game's French", 3, NULL, 0, 0);
    printf("clue_pages_test: %d failed\n", sBad);
    return sBad != 0;
}
