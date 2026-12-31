/* kana_key_test: the Japanese badge sort's key (port/include/port/kana_key.h): the disc's badges by their id, Paper
 * Cut's own by their shown name's kana, among them and not before them all. */
#include "port/kana_key.h"
#include <stdio.h>
#include <string.h>

static int sBad;
static void check(int ok, const char* what) {
    if (!ok) {
        printf("FAILED: %s\n", what);
        sBad++;
    }
}

int main(void) {
    /* Shift-JIS: "a", "ka", "n" in katakana and hiragana (83 41 / 82 A0, 83 4A / 82 A9, 83 93 / 82 F1) */
    static const char kA[] = "\x83\x41", kKa[] = "\x83\x4A", kN[] = "\x83\x93";
    char key[8];
    check(strcmp(portKanaKey(kKa, "anything", key, sizeof(key)), kKa) == 0, "a disc's badge keeps its id");
    check(strcmp(portKanaKey("pc_x", "\x82\xA9", key, sizeof(key)), kKa) == 0, "hiragana as katakana");
    check(strcmp(portKanaKey("pc_x", "\x82\xF1", key, sizeof(key)), kN) == 0, "the last hiragana");
    check(strcmp(portKanaKey("pc_x", kKa, key, sizeof(key)), kKa) == 0, "katakana as it is");
    check(strcmp(portKanaKey("pc_x", "\x82\xA9", key, sizeof(key)), kA) > 0 && strcmp(key, kN) < 0,
          "an own badge stands among the disc's, not before them");
    check(strcmp(portKanaKey("pc_x", "HP\x82\xA9", key, sizeof(key)), "HP\x83\x4A") == 0, "letters kept");
    check(strcmp(portKanaKey("pc_x", NULL, key, sizeof(key)), "pc_x") == 0, "no name: the id");
    check(strlen(portKanaKey("pc_x", "\x82\xA9\x82\xA9\x82\xA9\x82\xA9\x82\xA9", key, sizeof(key))) == 6, "never past its room");
    printf(sBad ? "kana_key_test: %d wrong\n" : "kana_key_test: ok\n", sBad);
    return sBad != 0;
}
