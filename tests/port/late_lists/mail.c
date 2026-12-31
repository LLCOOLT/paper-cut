/* late_lists_test: the friends' letter addresses (mail.txt, beside the friends' codes) */
#include "../../../port/src/common/friends_pc.c"

const char* lateMailFile(void) {
    return FC_DIR "/mail.txt";
}

void lateMailLook(void) {
    mailLoad();
}

/* a friend's address, and one never to be written to again, come meanwhile, and a friend is removed; the file has the
   first one's older address, and the removed one's. Another is removed and friends again at once (a new key), and one it
   says is removed is a friend again: both have the address they had */
void lateMailMeanwhile(void) {
    mailLoad();
    snprintf(M.pal[M.pals].key, sizeof(M.pal[0].key), "%s", "AAAAAAAA");
    snprintf(M.pal[M.pals++].mail, MAIL, "%s", "BBBBBBBB");
    snprintf(M.out[M.outs++], MAIL, "%s", "CCCCCCCC");
    mailSave();
    mailDrop("HHHHHHHH");
    mailDrop("KKKKKKKK");
    snprintf(M.pal[M.pals].key, sizeof(M.pal[0].key), "%s", "NNNNNNNN");
    snprintf(M.pal[M.pals++].mail, MAIL, "%s", "MMMMMMMM");
    snprintf(M.pal[M.pals].key, sizeof(M.pal[0].key), "%s", "PPPPPPPP");
    snprintf(M.pal[M.pals++].mail, MAIL, "%s", "QQQQQQQQ");
}
