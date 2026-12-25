/* Host unit test for the texts added to an open message window (port/include/port/large_text.h: portMsgAddLead,
 * portMsgPageEnds). A shop's own question ended "...?<o>" with no line break, and the shopkeeper's next line went on
 * behind it, out of the bubble. */
#include "port/large_text.h"
#include "port/scene_text.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* (what large_text_pc.c asks the game for) */
int portLabOn(const char* key) {
    (void)key;
    return 0;
}
int* portSettingsDeclare(const char* key, int def, int lo, int hi) {
    static int sOff;
    (void)key, (void)def, (void)lo, (void)hi;
    return &sOff;
}
int portStateSyncOn(void) {
    return 0;
}

/* (what port_text_pc.c does: nothing is drawn here) */
unsigned int portRandState(void) {
    return 0;
}
void portRandSetState(unsigned int seed) {
    (void)seed;
}

static int sFailures, sChecks;

static void same(const char* what, const char* got, const char* want) {
    sChecks++;
    if ((got == NULL) != (want == NULL) || (got != NULL && strcmp(got, want) != 0)) {
        sFailures++;
        fprintf(stderr, "%s: \"%s\", not \"%s\"\n", what, got != NULL ? got : "(null)", want != NULL ? want : "(null)");
    }
}

static void pages(const char* text, const char* want) {
    char* got = portMsgPageEnds(text);
    char* again;
    same(text, got, want);
    again = got != NULL ? portMsgPageEnds(got) : NULL;
    same("its own result again", again, NULL);
    free(again);
    free(got);
}

/* every letter 20 wide: 21 a line of the bubble's 430 */
static int noLead(unsigned char c) {
    (void)c;
    return 0;
}
static float wide20(const char* letter) {
    (void)letter;
    return 20.0f;
}

/* the text as a window shows it (msgdrv.c portMsgPageGuard: Paper Cut's own broken to fit, else as it is) */
static void shown(const char* text, char* out, int size) {
    static const PortTextMeasure kMeasure = {noLead, wide20, NULL};
    if (!portTextIsOwn(text) || portLargeTextWrap(text, out, size, 430.0f, 1.0f, 3, 0, &kMeasure) < 0) {
        snprintf(out, (size_t)size, "%s", text);
    } else {
        memmove(out, out + 13, strlen(out + 13) + 1); /* (past its "<scale 1.000>") */
    }
}

/* one game's text (tag its message's name or how a text itself is given) sent as SceneText is: the kind and the
 * letters, taken into one buffer used again and again, as the other game does */
static void sent(const char* what, const char* tag, const char* text, int ours, const char* want) {
    static char wire[256], there[256], a[512], b[512];
    unsigned char kind;
    kind = portSceneTextKind(tag, text);
    snprintf(wire, sizeof(wire), "%s", text);
    sChecks++;
    if (kind != (ours ? 3 : 1)) {
        sFailures++;
        fprintf(stderr, "%s: sent as %d\n", what, kind);
    }
    memcpy(there, wire, sizeof(there));
    shown(text, a, sizeof(a));
    shown(portSceneTextTaken(kind, there), b, sizeof(b));
    same(what, a, want);
    same("on the other screen", b, want);
}

int main(void) {
    static char line[] = "I see a long way, dear, on the moon.\n<k>";
    static char disc[] = "The disc's own line that nothing breaks.\n<k>";
    static char choice[] = "<select 0 1 0 0>\nYes\nNo";
    /* midLine, lines, a window with text not the disc's, our line, a choice answered */
    same("the disc's after the disc's", portMsgAddLead(0, 1, 0, 0, 1, "<p>\nCome again!\n<k>"), "");
    same("the disc's own, mid-line", portMsgAddLead(1, 0, 0, 0, 1, "<p>\nCome again!\n<k>"), "");
    same("the disc's after our question", portMsgAddLead(1, 0, 1, 0, 1, "<p>\nCome again!\n<k>"), "\n");
    same("the disc's after our ended line", portMsgAddLead(0, 1, 1, 0, 1, "<p>\nCome again!\n<k>"), "");
    same("ours with its own page turn", portMsgAddLead(0, 1, 1, 1, 1, "<p>\nHow many?\n<o>"), "");
    same("ours with it, mid-line", portMsgAddLead(1, 1, 1, 1, 1, "<p>\nHow many?\n<o>"), "\n");
    same("ours after a choice", portMsgAddLead(0, 1, 1, 1, 1, "Which one?<o>"), "<p>\n");
    same("ours after a choice, mid-line", portMsgAddLead(1, 0, 1, 1, 1, "Which one?<o>"), "\n<p>\n");
    same("ours after a line nobody answered", portMsgAddLead(1, 0, 1, 1, 0, "Alas...<k>"), "\n<k>\n<p>\n");
    same("ours on an empty page", portMsgAddLead(0, 0, 1, 1, 0, "Closed.<k>"), "");
    same("no text", portMsgAddLead(1, 1, 1, 1, 1, ""), "");

    pages("One.\n<k>\n<p>\nTwo.\n<k>", NULL);
    pages("One line, no page.<k>", NULL);
    pages("<p>\nA question?\n<o>", NULL);
    pages("One.<p>Two.<k>", "One.\n<k>\n<p>Two.<k>");
    pages("One.<k><p>Two.<k><p>Three.<k>", "One.\n<k><p>Two.\n<k><p>Three.<k>");
    pages("One.<k>\n<p>\nTwo.<k>", "One.\n<k>\n<p>\nTwo.<k>");
    pages("<col ff>One.</col><p>Two.", "<col ff>One.</col>\n\n<k>\n<p>Two."); /* (a break after a tag is the tag's) */
    pages("One.<wait 900><p>Two.", "One.<wait 900>\n\n<p>Two.");             /* (that page turns itself) */
    pages("<icon PAD_A 0.6 -20 34 -10><p>Two.", "<icon PAD_A 0.6 -20 34 -10>\n\n<k>\n<p>Two.");
    pages("<pos 0 40>One<p>Two", NULL);

    /* a scene's texts on the other players' screens */
    portTextOwn(line);
    portTextOwn(choice);
    sent("ours, added", NULL, line, 1, "I see a long way,\ndear, on the moon.\n<k>");
    sent("the disc's in the same buffer", NULL, disc, 0, disc);
    sent("ours as its box's first", "DIRECT", line, 1, "I see a long way,\ndear, on the moon.\n<k>");
    sChecks += 3;
    sFailures += portSceneTextKind("pc_mv_offer", line) != PORT_SCENE_TEXT_NAME;
    sFailures += portTextIsOwn(portSceneTextTaken(portSceneTextKind("DIRECT", choice), strdup(choice))) != 1;
    sFailures += portTextIsOwn(portSceneTextTaken(1, strdup(line))) != 0; /* (an older game's: as it was) */

    printf("msg_add_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
