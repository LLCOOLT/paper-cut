/* rando_plan_file_test.cpp's hold on the game's side (rando_plan_file_side.c, with the game's own headers) */
#ifdef __cplusplus
extern "C" {
#endif
void testNewFile(void);                                       /* a new file in play, as the randomizer's settings are */
int testFile(unsigned char* bytes, int put);                  /* the file in play's flags and words out, or put in */
void testSlotFile(int slot, const char* seed, int ap);        /* a file in the card's slot; seed "": not an open world's */
void testFrames(int n);                                       /* n frames later */
void testMakeFolder(const char* path);
int testStamp(void); /* another number each run */
void testHold(const char* path);                              /* that file is held by another program ("": none) */
#ifdef __cplusplus
}
#endif
