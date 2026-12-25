/* The linked remake folder's listing, never less than the folder has (port/include/port/remake_tree.h). */
#include "port/remake_tree.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEEP_HEAD "tree 1\n"
#define PROBES 8
#define TRIED ".tried" /* after a kept listing's name: a folder tried that isn't the link */

static int countLines(const char* s) {
    int n = 0;
    for (; s != NULL && *s != '\0'; s++) {
        n += *s == '\n';
    }
    return n;
}

int portTreeFewer(int now, int before) { return before - now > 5 && before - now > before / 50; }

/* the listing kept for tree (malloc'd), or NULL: none, another folder's, or a file cut off */
static char* keptRead(const char* path, const char* tree) {
    FILE* f = fopen(path, "rb");
    char* all;
    long size;
    char* at;
    size_t head = strlen(KEEP_HEAD), n = strlen(tree);
    if (f == NULL) {
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    all = size > 0 ? malloc((size_t)size + 1) : NULL;
    if (all == NULL || fread(all, 1, (size_t)size, f) != (size_t)size) {
        fclose(f);
        free(all);
        return NULL;
    }
    fclose(f);
    all[size] = '\0';
    if (strncmp(all, KEEP_HEAD, head) != 0 || strncmp(all + head, tree, n) != 0 || all[head + n] != '\n' ||
        all[size - 1] != '\n') {
        free(all);
        return NULL;
    }
    at = all + head + n + 1;
    memmove(all, at, strlen(at) + 1);
    return all;
}

/* written beside, then put in place: one cut off never stands for a whole one */
static void keptWrite(const char* path, const char* tree, const char* list) {
    char tmp[1200];
    FILE* f;
    int ok;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (f == NULL) {
        return;
    }
    ok = fprintf(f, "%s%s\n", KEEP_HEAD, tree) > 0 && fwrite(list, 1, strlen(list), f) == strlen(list);
    ok = fclose(f) == 0 && ok;
#ifdef _WIN32
    if (ok) {
        remove(path); /* (rename doesn't replace there) */
    }
#endif
    if (!ok || rename(tmp, path) != 0) {
        remove(tmp);
    }
}

static int byText(const void* a, const void* b) { return strcmp(*(const char* const*)a, *(const char* const*)b); }

/* the documents' addresses of a listing, cut out in place, sorted; their count */
static int uris(char* list, char** out, int max, int sort) {
    int n = 0;
    char* line = list;
    while (line != NULL && *line != '\0' && n < max) {
        char* nl = strchr(line, '\n');
        char *t1, *t2;
        if (nl != NULL) {
            *nl = '\0';
        }
        t1 = strchr(line, '\t');
        t2 = t1 != NULL ? strchr(t1 + 1, '\t') : NULL;
        if (t1 != NULL) {
            if (t2 != NULL) {
                *t2 = '\0';
            }
            out[n++] = t1 + 1;
        }
        line = nl != NULL ? nl + 1 : NULL;
    }
    if (sort) {
        qsort(out, (size_t)n, sizeof(*out), byText);
    }
    return n;
}

/* whether the files kept has and list (or NULL) hasn't are there: some of them, spread over all, every one opens */
static int lackedOpen(const PortTreeIo* io, const char* kept, const char* list) {
    const int nk = countLines(kept), nl = countLines(list);
    char* a = strdup(kept);
    char* b = strdup(list != NULL ? list : "");
    char** ka = malloc(sizeof(char*) * (size_t)(nk + 1));
    char** lb = malloc(sizeof(char*) * (size_t)(nl + 1));
    int i, n = 0, ok = 0;
    if (a != NULL && b != NULL && ka != NULL && lb != NULL) {
        const int have = uris(a, ka, nk, 0), listed = uris(b, lb, nl, 1);
        for (i = 0; i < have; i++) {
            if (bsearch(&ka[i], lb, (size_t)listed, sizeof(*lb), byText) == NULL) {
                ka[n++] = ka[i];
            }
        }
        ok = n > 0;
        for (i = 0; ok && i < PROBES; i++) {
            ok = io->opens(io->user, ka[(long long)i * (n - 1) / (PROBES - 1)]);
        }
    }
    free(a);
    free(b);
    free(ka);
    free(lb);
    return ok;
}

char* portTreeList(const PortTreeIo* io, const char* tree, const char* keepPath, char* picked, PortTreeResult* out) {
    char* kept = keptRead(keepPath, tree);
    char* list = picked != NULL ? picked : io->list(io->user, tree);
    int missed = list != NULL ? io->missed(io->user) : 0;
    out->before = countLines(kept);
    out->now = countLines(list);
    if (list == NULL || missed > 0 || portTreeFewer(out->now, out->before)) {
        if (kept != NULL || missed > 0) {
            /* once more: a provider that was busy answers the second time */
            char* again = io->list(io->user, tree);
            if (again != NULL && (list == NULL || countLines(again) >= out->now)) {
                free(list);
                list = again;
                missed = io->missed(io->user);
                out->now = countLines(list);
            } else {
                free(again);
            }
        }
    }
    if (list != NULL && missed == 0 && out->now > 0 && !portTreeFewer(out->now, out->before)) {
        if (kept == NULL || strcmp(kept, list) != 0) {
            keptWrite(keepPath, tree, list);
        }
        free(kept);
        out->state = PORT_TREE_WHOLE;
        return list;
    }
    if (kept != NULL && (out->now == 0 || portTreeFewer(out->now, out->before)) && lackedOpen(io, kept, list)) {
        free(list);
        out->state = PORT_TREE_KEPT;
        return kept;
    }
    free(kept);
    if (list == NULL) {
        out->state = PORT_TREE_NONE;
        return NULL;
    }
    if (picked != NULL && missed == 0 && out->now > 0) {
        keptWrite(keepPath, tree, list); /* (picked again as it is now: no longer compared with what it had) */
    }
    out->state = PORT_TREE_SHORT;
    return list;
}

const PortRootMark kPortRootMarks[] = {
    {"data/data_ui.elf.zst", 0, ""},
    {"ui/icon/icon.bntx.zst", 0, ""},
    {"sound/data/data_sndSystem.elf.zst", 0, ""},
    {"sound/sound.bfsar", 0, ""},
    {"msg/US_English_Final/hint.msbt", 0, ""},
    {"ui/cmn", 1, ""},
    {"character/pera", 1, ""},
    {"sound/stream", 1, ""},
    {"data/data_sndSystem.elf.zst", 0, "sound/"},
    {"sound.bfsar", 0, "sound/"},
    {NULL, 0, NULL},
};

static int sameText(const char* a, const char* b, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        const char x = a[i] >= 'A' && a[i] <= 'Z' ? (char)(a[i] + 32) : a[i];
        const char y = b[i] >= 'A' && b[i] <= 'Z' ? (char)(b[i] + 32) : b[i];
        if (x != y) {
            return 0;
        }
    }
    return 1;
}

const PortRootMark* portTreeRoot(const char* list, char* prefix, size_t size) {
    const PortRootMark* best = NULL;
    const char* at = NULL;
    size_t len = 0;
    const char* line = list;
    while (line != NULL && *line != '\0') {
        const char* nl = strchr(line, '\n');
        const char* end = nl != NULL ? nl : line + strlen(line);
        const char* t1 = memchr(line, '\t', (size_t)(end - line));
        const char* t2 = t1 != NULL ? memchr(t1 + 1, '\t', (size_t)(end - t1 - 1)) : NULL;
        if (t2 != NULL) {
            const char* rel = t2 + 1;
            const size_t l = (size_t)(end - rel);
            const PortRootMark* m;
            /* (a mark no better than the one had: not looked for) */
            for (m = kPortRootMarks; m->rel != NULL && (best == NULL || m <= best); m++) {
                const size_t k = strlen(m->rel);
                size_t i;
                int hit = 0;
                if (!m->dir) {
                    i = l >= k ? l - k : 0;
                    hit = l >= k && (i == 0 || rel[i - 1] == '/') && sameText(rel + i, m->rel, k);
                } else {
                    for (i = 0; !hit && i + k < l; i++) {
                        hit = (i == 0 || rel[i - 1] == '/') && rel[i + k] == '/' && sameText(rel + i, m->rel, k);
                    }
                    i -= hit ? 1 : 0;
                }
                if (hit && (m != best || i < len)) {
                    best = m;
                    at = rel;
                    len = i;
                    break;
                }
            }
        }
        line = nl != NULL ? nl + 1 : NULL;
    }
    if (best == NULL || len >= size) {
        return NULL;
    }
    memcpy(prefix, at, len);
    prefix[len] = '\0';
    return best;
}

/* A listing's answer. Each game has two: its stored source's, the only one the functions below speak of, and that of
 * another folder just tried (a disc list looked through, a pick): it says nothing of the link unless it becomes it. */
typedef struct Listing {
    char tree[1024]; /* (as the links keep it: an address longer than that is cut in all of them) */
    int listed;
    PortTreeResult r;
    PortTreeNote note;
    char keep[1100]; /* the file its last whole listing is kept in */
} Listing;
static Listing sStored[PORT_TREE_GAMES], sTried[PORT_TREE_GAMES];

static int sameTree(const char* a, const char* b) { return strncmp(a, b, sizeof(sStored[0].tree) - 1) == 0; }

void portTreeStored(int game, const char* source) {
    Listing* s = &sStored[game];
    Listing* t = &sTried[game];
    if (source == NULL) {
        source = "";
    }
    if (source[0] != '\0' && sameTree(s->tree, source)) {
        return; /* (the same one: what is known of it stays) */
    }
    if (source[0] != '\0' && t->listed && sameTree(t->tree, source)) {
        *s = *t; /* (the pick just listed is the link now, its whole listing with it) */
        snprintf(s->keep, sizeof(s->keep), "%.*s", (int)(strlen(t->keep) - strlen(TRIED)), t->keep);
#ifdef _WIN32
        remove(s->keep); /* (rename doesn't replace there) */
#endif
        rename(t->keep, s->keep); /* (none there: it wasn't whole. The old link's names its own tree, never taken for it) */
        memset(t, 0, sizeof(*t));
        return;
    }
    memset(s, 0, sizeof(*s));
    snprintf(s->tree, sizeof(s->tree), "%s", source);
}

char* portTreeListFor(int game, const PortTreeIo* io, void (*note)(PortTreeNote* out), const char* keepPath,
                      const char* tree, char* picked) {
    const int stored = sameTree(sStored[game].tree, tree);
    Listing* l = stored ? &sStored[game] : &sTried[game];
    char* list;
    snprintf(l->tree, sizeof(l->tree), "%s", tree);
    snprintf(l->keep, sizeof(l->keep), "%s%s", keepPath, stored ? "" : TRIED);
    list = portTreeList(io, tree, l->keep, picked, &l->r);
    note(&l->note);
    l->listed = 1;
    return list;
}

static const char* codeOf(const Listing* l, char* s, size_t size) {
    snprintf(s, size, "A%d L%d W%d M%d R%d E%d D%d", l->note.android, l->r.now, l->r.before, l->note.missed,
             l->note.reason, l->note.empty, l->note.deep);
    return s;
}

const char* portTreeCode(int game, int* missed, int* reason) {
    static char s[PORT_TREE_GAMES][96];
    const Listing* l = &sStored[game];
    if (missed != NULL) {
        *missed = l->listed ? l->note.missed : 0;
    }
    if (reason != NULL) {
        *reason = l->listed ? l->note.reason : 0;
    }
    return l->listed ? codeOf(l, s[game], sizeof(s[game])) : "";
}

int portTreePart(int game, int* files) {
    if (files != NULL) {
        *files = sStored[game].r.now;
    }
    return sStored[game].r.state == PORT_TREE_SHORT;
}

int portTreeLost(int game) {
    const Listing* l = &sStored[game];
    if (!l->listed || l->r.state == PORT_TREE_KEPT || (l->r.state != PORT_TREE_NONE && l->r.now > 0)) {
        return 0;
    }
    return l->note.reason == 5 ? 1 : 2; /* (5: refused, TreeLister.java) */
}

int portTreeFiles(int game) {
    const PortTreeResult* r = &sStored[game].r;
    return r->state == PORT_TREE_KEPT ? r->before : r->now;
}

#ifdef __ANDROID__
#include "port/android_pc.h"
#include "port/practice.h"
#include <unistd.h>

static char* androidList(void* user, const char* tree) {
    (void)user;
    return portAndroidListTree(tree);
}
static int androidMissed(void* user) {
    PortTreeNote n;
    (void)user;
    portAndroidListTreeNote(&n);
    return n.missed;
}
static int androidOpens(void* user, const char* uri) {
    const int fd = portAndroidOpenFd(uri);
    (void)user;
    if (fd < 0) {
        return 0;
    }
    close(fd);
    return 1;
}

char* portTreeListGame(int game, const char* tree, char* picked) {
    static const PortTreeIo kIo = {androidList, androidMissed, androidOpens, NULL};
    static const char* const kGame[PORT_TREE_GAMES] = {"remake", "spm", "ss"};
    static const char* const kState[] = {"can't be listed", "listed",
                                         "the listing lacked files that are there: the last whole one is used",
                                         "only a part of it is there"};
    char keep[1100], code[96];
    char* list;
    const Listing* l;
    snprintf(keep, sizeof(keep), "%s/%s_folder_list.txt", portPracticeUserDir(), kGame[game]);
    list = portTreeListFor(game, &kIo, portAndroidListTreeNote, keep, tree, picked);
    l = sameTree(sStored[game].tree, tree) ? &sStored[game] : &sTried[game];
    printf("[%s] %s: %s (%d files, %d the last time it was whole; %s)\n", kGame[game],
           l == &sStored[game] ? "the linked folder" : "a folder tried", kState[l->r.state], l->r.now, l->r.before,
           codeOf(l, code, sizeof(code)));
    fflush(stdout);
    return list;
}
#endif
