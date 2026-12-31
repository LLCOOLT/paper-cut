/* The game's font while its own file is read (src/manager/fontmgr.c, port/include/port/disc_error.h): the logos' end asks
 * for its room first and reads after, and a read that fails there holds the game with text to show. Until the font is
 * whole each letter is 0 wide, with the room empty as with a first piece of the file in it; and from then on they are
 * measured as ever. The real fontmgr.c over a font made here. */
#include "manager/fontmgr.h"
#include "manager/dvdmgr.h"
#include "mario/mariost.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern BinaryFontHeader* pfh;
extern BinaryFontInfo* pfi;
extern s32 charspace[]; /* the room between two letters, by language */
#define ROOM(n) (((n) - 1) * charspace[0])

static GlobalWork sWork;
GlobalWork* gp = &sWork;

#define CHECK(c)                                                                                                       \
    do {                                                                                                               \
        if (!(c)) {                                                                                                    \
            printf("font_read_test: line %d: %s\n", __LINE__, #c);                                                     \
            exit(1);                                                                                                   \
        }                                                                                                              \
    } while (0)

/* the font's file: its header, its information, one sheet of blank letters, a letter each for 0x20-0x7F, 8 wide */
#define GLYPHS 0x60
#define SHEET (128 * 192 / 2)
static union {
    u8 bytes[0x4000];
    u32 align;
} sFile;
static u32 sSize;

static void* block(u32 magic, u32 size) {
    BinaryFontBlock* b = (BinaryFontBlock*)(sFile.bytes + sSize);
    b->magic = magic;
    b->size = size;
    sSize += size;
    return b;
}

static void makeFile(void) {
    BinaryFontHeader* head = (BinaryFontHeader*)sFile.bytes;
    BinaryFontInfo* info;
    BinaryFontGlyph* glyph;
    BinaryFontMap* map;
    BinaryFontWidth* width;
    int i;
    sSize = sizeof(*head);
    head->blockcount = 4;
    info = (BinaryFontInfo*)block('INF1', sizeof(*info));
    info->replace = 1; /* (the exclamation mark, for a letter there is none of) */
    glyph = (BinaryFontGlyph*)block('GLY1', sizeof(*glyph) + SHEET);
    glyph->lastcode = GLYPHS - 1;
    glyph->cellwidth = 16;
    glyph->cellheight = 16;
    glyph->sheetsize = SHEET;
    glyph->sheetrows = 8;
    glyph->sheetcolumns = 12;
    glyph->sheetwidth = 128;
    glyph->sheetheight = 192;
    map = (BinaryFontMap*)block('MAP1', sizeof(*map));
    map->mapping = LINEAR_CHARACTER_MAP;
    map->firstchar = 0x20;
    map->lastchar = 0x7F;
    width = (BinaryFontWidth*)block('WID1', sizeof(*width) + GLYPHS * 2);
    width->lastcode = GLYPHS - 1;
    for (i = 0; i < GLYPHS * 2; i++) {
        ((u8*)(width + 1))[i] = (i & 1) ? 8 : 0;
    }
    head->size = sSize;
    CHECK(sSize <= sizeof(sFile.bytes));
}

/* what the window over a held game asks of the font (ui_kit_pc.c), while it isn't there */
static void nothingYet(void) {
    u16 lines = 0;
    CHECK(pfi == NULL);
    CHECK(FontGetMessageWidth("Try again") == ROOM(9));
    CHECK(FontGetMessageWidthLine("Can't read the game\nagain", &lines) == ROOM(19) && lines == 1);
}

static int sReads;
DVDEntry* DVDMgrOpen(const char* path, u8 priority, u16 unknown) {
    static DVDEntry sEntry;
    (void)priority, (void)unknown;
    return strstr(path, "/font/") != NULL ? NULL : &sEntry;
}
u32 DVDMgrGetLength(DVDEntry* entry) {
    (void)entry;
    return sSize;
}
void DVDMgrClose(DVDEntry* entry) {
    (void)entry;
}
s32 DVDMgrRead(DVDEntry* entry, void* address, u32 size, s32 offset) {
    u32 i;
    (void)entry, (void)offset;
    sReads++;
    CHECK(pfh == address);
    nothingYet(); /* (the first piece failed) */
    /* a first piece in, as it is on the disc: its numbers the other way round, all of its header */
    for (i = 0; i < size / 2; i += 4) {
        ((u8*)address)[i] = sFile.bytes[i + 3];
        ((u8*)address)[i + 1] = sFile.bytes[i + 2];
        ((u8*)address)[i + 2] = sFile.bytes[i + 1];
        ((u8*)address)[i + 3] = sFile.bytes[i];
    }
    nothingYet();
    memcpy(address, sFile.bytes, sSize);
    return (s32)size;
}

/* the rest of the game */
void* __memAlloc(s32 heap, u32 size) {
    (void)heap;
    return calloc(1, size);
}
char* getMarioStDvdRoot(void) {
    return "";
}
void portFontSwap(void* font, u32 size) {
    (void)font, (void)size;
}
void portFontNoGlyph(u32 code, u16 glyph) {
    (void)code, (void)glyph;
}
const char* portFontNoteText(const char* text) {
    return text;
}
int portTextIsOwn(const char* text) {
    (void)text;
    return 0;
}
size_t portTextCharLen(const char* p) {
    return p[0] != '\0';
}

int main(void) {
    makeFile();
    CHECK(FontGetMessageWidth("Try again") == ROOM(9)); /* (before the logos) */
    fontmgrTexSetup();
    CHECK(sReads == 1 && pfi != NULL);
    CHECK(FontGetMessageWidth("Try again") == ROOM(9) + 8 * 8 + 7); /* (the space is 7 wide: JUTFontSetup) */
    printf("font_read_test: ok\n");
    return 0;
}
