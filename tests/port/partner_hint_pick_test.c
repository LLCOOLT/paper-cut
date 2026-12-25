/* The partner's hints' choice (port/src/common/partner_hint_pick_pc.c) on rows of our own */
#include <stdio.h>
#include <string.h>

#include "port/partner_hints.h"

static int sBad;
static const char* sSkip;
static int inBox(void* u, const char* b) { return strcmp((const char*)u, b) == 0; }
static int flag(void* u, const char* f) { (void)u; return f[0] == 's' ? 1 : f[0] == 'c' ? 0 : -1; }
static int skip(void* u, const char* l) { (void)u; return sSkip != NULL && strcmp(sSkip, l) == 0; }

static const PhRow kRows[] = {
    {10, 20, "", "", 0, 1, PH_NONE, "", 0, "step"},
    {10, -1, "aaa", "", 0, 1, PH_NONE, "", 0, "area"},
    {10, -1, "aaa_01", "", 0, 1, PH_NONE, "", 1, "room"},
    {10, -1, "", "box1,box2", 0, 1, PH_NONE, "", 0, "box"},
    {11, -1, "-aaa", "", 0, 1, PH_NONE, "", 0, "elsewhere"},
    {11, -1, "aaa,-aaa_02", "", 0, 1, PH_NONE, "", 0, "area but one"},
    {12, -1, "", "", 3, 1, PH_NONE, "", 0, "out"},
    {13, -1, "", "", 0, 1, PH_ALL, "set1,-clear1", 0, "all"},
    {13, -1, "", "", 0, 1, PH_ALL, "set1,clear1", 9, "not all"},
    {14, -1, "", "", 0, 1, PH_ALL, "set1,unknown", 0, "unsure"},
    {15, -1, "", "", 0, 1, PH_ANY, "clear1,set1", 0, "any"},
    {16, -1, "", "", 0, 1, PH_SCRIPT, "f", 0, "script"},
    {17, -1, "", "", 0, 2, PH_TRUE, "", 0, "second partner"},
    {18, -1, "", "", 0, 1, PH_ALL, "", 0, "no flags"},
    {30, -1, "", "", 0, 0, PH_NONE, "", PH_RANDOM, "r0"},
    {30, -1, "", "", 0, 0, PH_NONE, "", PH_RANDOM, "r1"},
    {-1, -1, "", "", 0, 0, PH_TRUE, "", 9, "no step"},
};

static void want(int line, int step, const char* room, const char* box, int out, unsigned have, unsigned random,
                 const char* label, const char* unsure) {
    PhNow now = {step, room, out, have, random, inBox, flag, skip, (void*)box};
    int u = -1;
    const int i = phPick(kRows, (int)(sizeof(kRows) / sizeof(kRows[0])), &now, &u);
    const char* got = i < 0 ? "" : kRows[i].label;
    const char* gotU = u < 0 ? "" : kRows[u].label;
    if (strcmp(got, label) != 0 || strcmp(gotU, unsure) != 0) {
        printf("line %d: \"%s\" (unsure \"%s\"), wanted \"%s\" (\"%s\")\n", line, got, gotU, label, unsure);
        sBad = 1;
    }
}
#define WANT(...) want(__LINE__, __VA_ARGS__)

int main(void) {
    WANT(10, "bbb_01", "", 1, 2, 0, "step", "");
    WANT(10, "aaa_02", "", 1, 2, 0, "area", "");
    WANT(10, "aaa_01", "", 1, 2, 0, "room", "");
    WANT(10, "aaa_01", "box2", 1, 2, 0, "box", "");
    WANT(10, "aaab_01", "", 1, 2, 0, "step", "");
    WANT(9, "aaa_01", "", 1, 2, 0, "", "");
    WANT(20, "aaa_01", "", 1, 2, 0, "step", "");
    WANT(10, "aaa_01", "", 1, 0, 0, "", ""); /* (nobody who hasn't joined) */
    WANT(11, "bbb_01", "", 1, 2, 0, "elsewhere", "");
    WANT(11, "aaa_03", "", 1, 2, 0, "area but one", "");
    WANT(11, "aaa_02", "", 1, 2, 0, "step", "");
    WANT(12, "bbb_01", "", 3, 2, 0, "out", "");
    WANT(12, "bbb_01", "", 1, 2, 0, "step", "");
    WANT(13, "bbb_01", "", 1, 2, 0, "all", "");
    WANT(14, "bbb_01", "", 1, 2, 0, "step", "unsure");
    WANT(15, "bbb_01", "", 1, 2, 0, "any", "");
    WANT(16, "bbb_01", "", 1, 2, 0, "step", "script");
    WANT(17, "bbb_01", "", 1, 6, 0, "second partner", "");
    WANT(17, "bbb_01", "", 1, 2, 0, "step", "");
    WANT(18, "bbb_01", "", 1, 2, 0, "no flags", "");
    WANT(30, "bbb_01", "", 1, 2, 4, "r0", "");
    WANT(30, "bbb_01", "", 1, 2, 7, "r1", "");
    sSkip = "area";
    WANT(10, "aaa_02", "", 1, 2, 0, "step", "");
    printf("partner_hint_pick_test: %s\n", sBad ? "FAILED" : "all passed");
    return sBad;
}
