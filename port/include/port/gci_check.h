/* Is this a whole memory card file, under its own name? (save sync: port/src/aurora/save_sync_aurora.c)
 *
 * The card is a folder of .gci files (Aurora's GCI folder card). One file that isn't whole there (a sync app still
 * writing it, a download cut off) stops the whole card from mounting, every save on it out of reach; a copy a sync
 * app made beside it ("... (1).gci", "....sync-conflict-....gci", "... (conflicted copy).gci") is another file with
 * the same save inside. Neither is brought in or sent out: only a file whose size is its header's block count of
 * 8 KiB blocks after the 64-byte header, and whose name is the one the card gives the save in its header
 * ("01-G8ME-mariost_save_file.gci": maker-game-file name, as Aurora's card folder names it).
 *
 * Header-only plain C (no SDL), unit-tested by tests/port/save_sync_test.c. */
#ifndef PORT_GCI_CHECK_H
#define PORT_GCI_CHECK_H

#include <stddef.h>
#include <string.h>

#define PORT_GCI_HEADER 0x40
#define PORT_GCI_BLOCK 0x2000
#define PORT_GCI_NAME_MAX 32 /* the card's file name field */

/* What a file read from a sync folder (or about to go there) is */
enum {
    PORT_GCI_OK = 0,
    PORT_GCI_PARTIAL,    /* not whole: shorter or longer than its header says (still arriving, cut off) */
    PORT_GCI_OTHER_NAME, /* whole, but named other than its save (a sync app's extra copy) */
};

/* the card's name for the save in header ("<maker>-<game>-<file name>.gci", the characters a file name can't
 * have as '_'): 1, or 0 when the header holds none */
static inline int portGciCardName(const unsigned char* header, char* out, size_t size) {
    static const char kBad[] = "<>:\"/\\|?*";
    char name[2 + 1 + 4 + 1 + PORT_GCI_NAME_MAX + 4 + 1];
    size_t n = 0, i, len = 0;
    for (i = 0; i < 6; i++) {
        if (header[i] == 0) {
            return 0; /* (no game code or maker: no save) */
        }
    }
    while (len < PORT_GCI_NAME_MAX && header[8 + len] != 0) {
        len++;
    }
    name[n++] = (char)header[4];
    name[n++] = (char)header[5];
    name[n++] = '-';
    for (i = 0; i < 4; i++) {
        name[n++] = (char)header[i];
    }
    name[n++] = '-';
    for (i = 0; i < len; i++) {
        name[n++] = (char)header[8 + i];
    }
    for (i = 0; i < n; i++) {
        if ((unsigned char)name[i] < 32 || strchr(kBad, name[i]) != NULL) {
            name[i] = '_';
        }
    }
    memcpy(name + n, ".gci", 5);
    if (size == 0 || n + 5 > size) {
        return 0;
    }
    memcpy(out, name, n + 5);
    return 1;
}

/* data (size bytes), a file named name: PORT_GCI_OK, PARTIAL or OTHER_NAME */
static inline int portGciCheck(const unsigned char* data, size_t size, const char* name) {
    char own[64];
    size_t blocks;
    if (data == NULL || size < PORT_GCI_HEADER) {
        return PORT_GCI_PARTIAL;
    }
    blocks = ((size_t)data[0x38] << 8) | data[0x39];
    if (blocks == 0 || size != PORT_GCI_HEADER + blocks * PORT_GCI_BLOCK) {
        return PORT_GCI_PARTIAL;
    }
    if (name == NULL || !portGciCardName(data, own, sizeof(own)) || strcmp(own, name) != 0) {
        return PORT_GCI_OTHER_NAME;
    }
    return PORT_GCI_OK;
}

#endif
