/* friends_ask_test: the Party tab's pages, the game's own (win_party.c's static page maker) */
#include "../../src/window/win_party.c"

/* the members shown on every page, those of a game not linked aside; their count */
int friendsPartyTab(int* members, int max) {
    static const s32 kPages[] = {WIN_PARTY_PAGE_TTYD, WIN_PARTY_PAGE_PM64, WIN_PARTY_PAGE_PIXL1, WIN_PARTY_PAGE_PIXL2,
                                 WIN_PARTY_PAGE_LUIGI};
    s32 out[8], k, n, i;
    int count = 0;
    for (k = 0; k < (s32)(sizeof(kPages) / sizeof(kPages[0])); k++) {
        n = winPartyPageMembers(kPages[k], out);
        for (i = 0; i < n && count < max; i++) {
            members[count++] = out[i];
        }
    }
    return count;
}
