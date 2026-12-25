#pragma once
/* Where the linked remake has its shortcut pipes and its Save and Heart Blocks (port/src/common/remake_places_pc.c;
 * 0.7.1): read from the player's own files as a room is entered, never kept here. Not linked, or not to be read:
 * the caller's own choice stands. */
#ifdef __cplusplus
extern "C" {
#endif

/* the pipe in map that leads to room `to`, on our floor: 1 and at; 0 not linked, not read, or no floor of ours there */
int portRemakePlacePipe(const char* map, const char* to, float at[3]);

typedef struct PortRemakeBlock {
    int heart;   /* 0 a Save Block, 1 a Heart Block */
    int price;   /* a Heart Block's coins */
    float at[3]; /* its place in our room, as high as the remake has it */
} PortRemakeBlock;
/* the Save and Heart Blocks the remake has in map, its game's own too: how many (0 not linked, or not read) */
int portRemakePlaceBlocks(const char* map, PortRemakeBlock* out, int max);

#ifdef __cplusplus
}
#endif
