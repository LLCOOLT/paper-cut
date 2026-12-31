/* file_wait_test.c: what filemgr.c names and the way tested never calls. Its own file: no header, so a name's own
 * parameters don't matter. */
#define STUB(name)                                                                                                     \
    int name(void);                                                                                                    \
    int name(void) {                                                                                                   \
        return 0;                                                                                                      \
    }
STUB(OSPanic)
STUB(portAnimDecode)
STUB(portAnimRelease)
STUB(portCompanionFileFree)
STUB(portGXRegisterDiscBlob)
STUB(portGXUnregisterDiscBlob)
STUB(portTplDecode)
STUB(portTplRelease)
void* arcOpen(void);
void* arcOpen(void) { /* (no archive: every file is the disc's) */
    return 0;
}
void* portCompanionFileAlloc(void);
void* portCompanionFileAlloc(void) {
    return 0;
}
char* portSymbolName(void);
char* portSymbolName(void) {
    return "";
}
int gPortCompanionMenu;
