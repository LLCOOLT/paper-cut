/* ap_items_test: its game (game.c), as the test (items_test.cpp) plays it */
#ifndef AP_ITEMS_GAME_H
#define AP_ITEMS_GAME_H
#ifdef __cplusplus
extern "C" {
#endif
void gameNew(void);
int gameSave(void* out); /* the file as it would be saved (NULL: its size only) */
void gameLoad(const void* from);
void gamePut(const void* from); /* the same file's words and pouch put back, no load (a chapter replay's end) */
void gameStory(int story);
void gameOpen(int chapter, int story); /* the file is an open-world one, that chapter's own story */
void gameMode(const char* leave, int lending); /* a mode of Paper Cut's runs: its Leave row (NULL: none), what it lent */
void gameMap(const char* map);
void gameSequence(int seq); /* the sequence up (driver/seqdrv.h); a file's field without it */
int gameHp(void);
int gameHas(int item);
int gameStarPieces(void);
void gameFillBag(int item);
void gameDrop(int item);
void gameRoom(void);
int gameLay(const void* word, int gswf, int own); /* own: the flag is the item's own, saved as it is taken */
int gameBuy(const void* word);
int gameItem(int handle);
int gameGive(const void* word, int item); /* an event that has read a place's word hands over an item */
int gameCoins(const void* word);          /* ... pays coins, by the count's word: 1 when the place gave its own item */
int gameDazzle(int* price);               /* Dazzle's next reward: 0 none, -1 he sells his own badges */
int gameDazzleBuy(void);
extern int gameJoined;                    /* the partners who joined (a bit each) */
int gameTake(int handle);
void gameLeave(int handle, int gone); /* the full bag's list after it: that one goes (gone: eaten, or to storage) */
#ifdef __cplusplus
}
#endif
#endif
