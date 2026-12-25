/* Host unit test for the linked remake folder's listing on a phone (port/include/port/remake_tree.h): a listing that
 * fails half way, lacks a folder or shrinks never stands for the whole folder. The provider and its files are made up
 * here (no remake data). */
#include "port/remake_tree.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int sFailures, sChecks;
#define CHECK(c)                                                                  \
    do {                                                                          \
        sChecks++;                                                                \
        if (!(c)) {                                                               \
            sFailures++;                                                          \
            fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #c); \
        }                                                                         \
    } while (0)

#define KEEP "remake_tree_test_keep.txt"
#define TREE "content://made.up/tree/a"

/* the provider: the folder has `there` files; the first `bad` listings give only `gives` of them (-1: no listing) and
   say `missed` folders gave no answer, those after are whole */
typedef struct Fake {
    int there, bad, gives, missed;
    int asked, opened, last;
} Fake;

static char* make(int n) {
    char* s = malloc((size_t)n * 48 + 1);
    size_t at = 0;
    int i;
    s[0] = '\0';
    for (i = 0; i < n; i++) {
        at += (size_t)sprintf(s + at, "f%d\tcontent://f/%d\tdir%d/f%d\n", i, i, i / 100, i);
    }
    return s;
}
static char* fakeList(void* user, const char* tree) {
    Fake* f = user;
    CHECK(strcmp(tree, TREE) == 0);
    f->last = f->asked++ < f->bad;
    if (!f->last) {
        return make(f->there);
    }
    return f->gives < 0 ? NULL : make(f->gives);
}
static int fakeMissed(void* user) {
    Fake* f = user;
    return f->last ? f->missed : 0;
}
static int fakeOpens(void* user, const char* uri) {
    Fake* f = user;
    f->opened++;
    return atoi(uri + strlen("content://f/")) < f->there;
}

static int lines(const char* s) {
    int n = 0;
    for (; s != NULL && *s != '\0'; s++) {
        n += *s == '\n';
    }
    return n;
}

/* one look at the folder: the files the game gets (-1: no listing), its state in *state */
static int look(Fake* f, int picked, int* state) {
    const PortTreeIo io = {fakeList, fakeMissed, fakeOpens, f};
    PortTreeResult r;
    char* given = picked ? fakeList(f, TREE) : NULL;
    char* list = portTreeList(&io, TREE, KEEP, given, &r);
    const int n = list != NULL ? lines(list) : -1;
    free(list);
    *state = r.state;
    return n;
}

/* the RomFS's root in copies that lack parts of it */
static void rootIs(const char* what, const char* list, const char* want, const char* add) {
    char prefix[200];
    const PortRootMark* m = portTreeRoot(list, prefix, sizeof(prefix));
    const int ok = want == NULL ? m == NULL : m != NULL && strcmp(prefix, want) == 0 && strcmp(m->add, add) == 0;
    if (!ok) {
        printf("%s\n", what);
    }
    CHECK(ok);
}
static void roots(void) {
    rootIs("root: a whole copy", "a\tu\tui/cmn/a\nb\tu\tdata/data_ui.elf.zst\n", "", "");
    rootIs("root: the shortest", "b\tu\told/romfs/data/data_ui.elf.zst\nb\tu\tromfs/data/data_ui.elf.zst\n", "romfs/", "");
    rootIs("root: ui and sound alone, no data", "s\tu\tMy copy/sound/sound.bfsar\ni\tu\tMy copy/ui/icon/icon.bntx.zst\n",
           "My copy/", "");
    rootIs("root: characters alone", "c\tu\tromfs/character/pera/x.zst\n", "romfs/", "");
    rootIs("root: names in capitals", "c\tu\tROMFS/UI/Icon/icon.bntx.zst\n", "ROMFS/", "");
    rootIs("root: the sound folder picked", "s\tu\tstream/a.opus\ns\tu\tsound.bfsar\n", "", "sound/");
    rootIs("root: nothing of the remake's", "s\tu\tmusic/a.opus\ns\tu\tgui/cmn/x\n", NULL, "");
    rootIs("root: an empty listing", "", NULL, "");
}

int main(void) {
    int st;
    remove(KEEP);
    CHECK(portTreeFewer(120, 9962) && portTreeFewer(9000, 9962) && !portTreeFewer(9950, 9962) &&
          !portTreeFewer(9962, 120) && !portTreeFewer(0, 0) && !portTreeFewer(3, 6));

    /* nothing kept yet, and a listing with folders missing both times: what there is, said, not kept as whole */
    {
        Fake f = {9962, 99, 120, 2, 0, 0, 0};
        CHECK(look(&f, 0, &st) == 120 && st == PORT_TREE_SHORT && f.asked == 2);
    }
    /* the first whole one: kept */
    {
        Fake f = {9962, 0, 0, 0, 0, 0, 0};
        CHECK(look(&f, 0, &st) == 9962 && st == PORT_TREE_WHOLE && f.asked == 1);
    }
    /* it fails half way once: the second time gives it all */
    {
        Fake f = {9962, 1, 120, 1, 0, 0, 0};
        CHECK(look(&f, 0, &st) == 9962 && st == PORT_TREE_WHOLE && f.asked == 2);
    }
    /* it stops at 120 every time, with and without saying so, or gives nothing: the files are there, the kept one */
    {
        Fake said = {9962, 99, 120, 3, 0, 0, 0}, silent = {9962, 99, 120, 0, 0, 0, 0}, none = {9962, 99, -1, 0, 0, 0, 0};
        CHECK(look(&said, 0, &st) == 9962 && st == PORT_TREE_KEPT);
        CHECK(look(&silent, 0, &st) == 9962 && st == PORT_TREE_KEPT && silent.opened > 0);
        CHECK(look(&none, 0, &st) == 9962 && st == PORT_TREE_KEPT);
    }
    /* the files are gone: said, at each look, and the whole count is still the one to compare with */
    {
        Fake f = {120, 0, 0, 0, 0, 0, 0};
        CHECK(look(&f, 0, &st) == 120 && st == PORT_TREE_SHORT);
        CHECK(look(&f, 0, &st) == 120 && st == PORT_TREE_SHORT);
    }
    /* the whole folder gone, its grant lost: none, as before */
    {
        Fake f = {0, 99, -1, 0, 0, 0, 0};
        CHECK(look(&f, 0, &st) == -1 && st == PORT_TREE_NONE);
    }
    /* put back: whole again by itself */
    {
        Fake f = {9962, 0, 0, 0, 0, 0, 0};
        CHECK(look(&f, 0, &st) == 9962 && st == PORT_TREE_WHOLE);
    }
    /* picked again while a listing lacks files that are there: the kept one; picked with them gone: said once, then
       what the folder is now */
    {
        Fake cut = {9962, 99, 120, 0, 0, 0, 0}, less = {5000, 0, 0, 0, 0, 0, 0};
        CHECK(look(&cut, 1, &st) == 9962 && st == PORT_TREE_KEPT);
        CHECK(look(&less, 1, &st) == 5000 && st == PORT_TREE_SHORT);
        CHECK(look(&less, 0, &st) == 5000 && st == PORT_TREE_WHOLE);
    }
    /* not one file, and nothing said to be wrong (a folder the system looks into and shows empty): never whole, never
       kept; picked as well; with a whole one kept before, that one while its files open */
    {
        Fake f = {0, 0, 0, 0, 0, 0, 0}, blank = {5000, 99, 0, 0, 0, 0, 0};
        CHECK(look(&blank, 0, &st) == 5000 && st == PORT_TREE_KEPT);
        remove(KEEP);
        CHECK(look(&f, 0, &st) == 0 && st == PORT_TREE_SHORT);
        CHECK(look(&f, 1, &st) == 0 && st == PORT_TREE_SHORT);
        CHECK(fopen(KEEP, "rb") == NULL);
    }
    /* a kept file that was cut off isn't taken */
    {
        FILE* f = fopen(KEEP, "wb");
        Fake l = {300, 0, 0, 0, 0, 0, 0};
        fputs("tree 1\n" TREE "\nf0\tcontent://f/0\td", f);
        fclose(f);
        CHECK(look(&l, 0, &st) == 300 && st == PORT_TREE_WHOLE);
    }
    remove(KEEP);
    roots();
    printf("remake_tree_test: %d checks, %d failed\n", sChecks, sFailures);
    return sFailures != 0;
}
