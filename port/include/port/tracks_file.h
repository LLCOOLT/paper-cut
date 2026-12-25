#ifndef PORT_TRACKS_FILE_H
#define PORT_TRACKS_FILE_H

/* A linked game's tracks.txt (Super Paper Mario's, Sticker Star's) at a later link that has more music than the one it
 * was written at (port/src/common/tracks_file_pc.c). The file is the player's: what stands in it is never changed,
 * moved or taken out. Only streams it doesn't name anywhere are added, at its end, and a game track gets one of those
 * only where the file has Paper Cut's own empty line for it ("# BGM_X = ", written when no stream was there for it).
 * Plain C, no game types: tests/port/tracks_file_test.c. */

#ifdef __cplusplus
extern "C" {
#endif

/* 1: name stands somewhere in text as a word of its own (a line, a comment, the list of streams) */
int portTracksFileNames(const char* text, const char* name);

enum {
    PORT_TRACKS_LINE_NONE,  /* no line for it: taken out by the player, or never there */
    PORT_TRACKS_LINE_BLANK, /* only "# KEY = ": Paper Cut's own, no stream was there for it */
    PORT_TRACKS_LINE_SAID,  /* a line with a stream, one commented out, or one emptied ("KEY = "): the player's */
};
/* key: a game track's name, or one with its places ("BGM_X@hei,tik") */
int portTracksFileLine(const char* text, const char* key);

/* the whole file (malloc'd, "\0"-ended), NULL when it can't be read */
char* portTracksFileRead(const char* path);
/* add written after what the file has (whole or not at all: port/file_write.h); 1 written */
int portTracksFileAdd(const char* path, const char* text, const char* add);

#ifdef __cplusplus
}
#endif

#endif
