#ifndef PORT_REMAKE_TREE_H
#define PORT_REMAKE_TREE_H

/* The linked remake folder's listing on a phone, never less than the folder has (port/src/common/remake_tree_pc.c).
 * Plain C, no game types: tests/port/remake_tree_test.c runs it on listings made up in the test.
 *
 * Android gives a picked folder's files through a content provider, a folder at a time, and any of those answers can
 * fail: a folder skipped was files the game took for not there (a player's thousands became 120, the remake's menus
 * among the rest). So the last whole listing is kept beside the settings, and one that has clearly fewer files is
 * looked into: made again, then some of the files it lacks are opened. They open: the listing was at fault and the
 * kept one is used. They don't: the files are gone, which the player is told (SHORT), and the kept count stays the one
 * to compare with until the folder is picked again.
 *
 * A listing: a line a file, "name\tdocument URI\tpath under the tree" (port/android_pc.h portAndroidListTree). */

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct PortTreeIo {
    char* (*list)(void* user, const char* tree);  /* the listing (malloc'd), NULL when the folder can't be listed */
    int (*missed)(void* user);                    /* of the last list: the folders in it that gave no answer */
    int (*opens)(void* user, const char* uri);    /* 1: that file can be opened */
    void* user;
} PortTreeIo;

enum {
    PORT_TREE_NONE,  /* can't be listed, and the files kept from before don't open either: NULL */
    PORT_TREE_WHOLE, /* listed */
    PORT_TREE_KEPT,  /* the listing failed or lacked files that are there: the last whole one */
    PORT_TREE_SHORT  /* files are missing, or there is not one: what there is */
};

/* what a listing says of itself (Android: TreeLister.java) */
typedef struct PortTreeNote {
    int files;
    int missed;  /* folders without a whole answer: their files aren't in it */
    int reason;  /* of the first: 1 no answer, 2 still loading, 3 cut short, 4 the provider's error, 5 refused, 6 failed,
                    7 too many names */
    int empty;   /* folders given as empty */
    int deep;    /* folders too far down, not looked into */
    int android; /* the system's API level */
} PortTreeNote;

typedef struct PortTreeResult {
    int state;
    int now;    /* the files the last listing had */
    int before; /* the last whole listing's (0: none kept) */
} PortTreeResult;

/* 1: now is clearly fewer than before (more than one in fifty gone, and more than a handful) */
int portTreeFewer(int now, int before);

/* tree's listing (free it), or NULL. keepPath: the file the last whole listing is kept in. picked: a listing just made
 * because the player picked the folder (taken; NULL: listed here); what it has is then what later ones compare with,
 * unless the files it lacks are there. */
char* portTreeList(const PortTreeIo* io, const char* tree, const char* keepPath, char* picked, PortTreeResult* out);

/* What tells where the RomFS's root is in the player's copy, the best first. No one of them is in every copy: a phone's
 * often has only the folders its look needs. Only the first was looked for before, and in a copy without data/ none of
 * the remake's names were found: 120 icons of 425 and no windows. */
typedef struct PortRootMark {
    const char* rel; /* under the root (add: the root's sound folder alone was picked; its files' paths lack that) */
    int dir;
    const char* add;
} PortRootMark;
extern const PortRootMark kPortRootMarks[]; /* ends with rel NULL */
/* the root in a listing: the path before it ("" or ending in '/') in prefix; the mark found, or NULL */
const PortRootMark* portTreeRoot(const char* list, char* prefix, size_t size);

/* The linked games whose folder Android's picker gave: each one's last whole listing kept in the user folder */
enum { PORT_TREE_REMAKE, PORT_TREE_SPM, PORT_TREE_SS, PORT_TREE_GAMES };
/* The game's stored source: the folder or file its link is kept as, linked or not readable now; NULL or "": none. Called
 * wherever that changes, and before it is read back. What portTreePart, Lost, Files and Code say is only of this one; a
 * folder just tried becomes it here with what its listing said. */
void portTreeStored(int game, const char* source);
/* portTreeList for a game's folder: the stored source, or another one tried (looked through, picked, perhaps refused),
 * whose answer and kept listing (beside keepPath) stay apart from the stored one's. note: that listing's */
char* portTreeListFor(int game, const PortTreeIo* io, void (*note)(PortTreeNote* out), const char* keepPath,
                      const char* tree, char* picked);
#ifdef __ANDROID__
/* portTreeListFor with Android's own listing (port/android_pc.h); logged */
char* portTreeListGame(int game, const char* tree, char* picked);
#endif
/* 1: only a part of the game's stored folder could be read; *files the files it has */
int portTreePart(int game, int* files);
/* The game's folder gave nothing at all: 1 the system refuses it (its access lost: up to 0.7.0 the move from an old
 * one-version app left it behind), 2 for another reason (moved, deleted, empty); 0 it can be read, or it is no picked
 * tree */
int portTreeLost(int game);
/* the files of the game's folder, 0 when it is no picked tree */
int portTreeFiles(int game);
/* a line for a screenshot, "A30 L9962 W9962 M0 R0 E0 D0": Android's level, the files listed now and the last time it was
 * whole, and the note's missed, reason, empty and deep; "" when the game is no picked tree. *missed, *reason (or NULL) */
const char* portTreeCode(int game, int* missed, int* reason);

#ifdef __cplusplus
}
#endif

#endif
