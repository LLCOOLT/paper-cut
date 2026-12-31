/* Native test: the Punis' way back to Mario in the Great Tree's mazes (rels/mri/src/mri_puni.c, the game's own code and
 * tables; no disc, no game run). From a block Mario stands in, every block a Puni can walk has its number of steps to him
 * and a neighbour one step nearer, no more than one floor height apart; walls and heights stay the table's. The tables are
 * bytes, high byte first: read the other way round, a floor of height 2 was one 32 steps away, and lost Punis walked off
 * to the middle of the room or stood. */
#include "../../rels/mri/src/mri_puni.c"

static int sWrong;
#undef _mapAlloc
void* mapalloc_base_ptr;
void* _mapAlloc(void* heap, u32 size) { return (void)heap, calloc(1, size); }

/* kind: Punigp's; the block Mario stands in; the walkable blocks he can be reached from */
static void maze(const char* name, int kind, int w, int h, u8* table, float maxY, float minY, int bx, int bz, int want) {
    const int step[4] = {-w, w, -1, 1};
    Vec pos = {0.0f, (maxY + minY) / 2.0f, 0.0f};
    int i, k, reached = 0;
    s32 gotX, gotZ;
    Punigp->mapKind = kind;
    puniMapInit();
    puniMapDataSet(w, h, table, maxY, minY);
    puniMapBlk2Pos(bx, bz, &pos.x, &pos.z);
    puniMapPos2Blk(pos.x, pos.z, &gotX, &gotZ);
    puniMapFindbuff(pos);
    if (gotX != bx || gotZ != bz || !Punimap->inRange) {
        printf("%s: block %d %d isn't in the room\n", name, bx, bz);
        sWrong++;
        return;
    }
    for (i = 0; i < w * h; i++) {
        const unsigned v = Punimap->data[i], cell = table[i * 2] << 8 | table[i * 2 + 1];
        const unsigned far = v & 0xFF;
        int nearer = 0;
        if ((v & 0xFF00) != (cell & 0xFF00) || (cell == 0xFFFF && v != 0xFFFF)) {
            printf("%s: block %d %d is %04X, the table's %04X\n", name, i % w, i / w, v, cell);
            sWrong++;
            continue;
        }
        if (cell == 0xFFFF || far == 0) {
            continue;
        }
        reached++;
        for (k = 0; k < 4; k++) {
            const int n = i + step[k];
            if (n >= 0 && n < w * h && Punimap->data[n] != 0xFFFF && (Punimap->data[n] & 0xFF) == far - 1 &&
                abs((int)(Punimap->data[n] & 0xF000) - (int)(v & 0xF000)) <= 0x1000) {
                nearer = 1;
            }
        }
        if (far > 1 ? !nearer : i != bx + bz * w) {
            printf("%s: block %d %d is %u steps away, and no neighbour is nearer\n", name, i % w, i / w, far);
            sWrong++;
        }
    }
    if (reached != want) {
        printf("%s: %d blocks have a way to Mario, not %d\n", name, reached, want);
        sWrong++;
    }
}

int main(void) {
    static PuniWork gp_;
    Punigp = &gp_;
    maze("mri_06", 1, 13, 5, puniMapdata_MRI_06, 50.0f, -1.0f, 1, 1, 23);
    maze("mri_09", 2, 7, 6, puniMapdata_MRI_09, 150.0f, -1.0f, 3, 3, 20);
    maze("mri_09, its panels gone", 2, 7, 6, puniMapdata_MRI_09_01, 150.0f, -1.0f, 3, 3, 15);
    maze("mri_16", 3, 11, 9, puniMapdata_MRI_16, -269.0f, -320.0f, 5, 4, 35);
    printf("puni_maze_test: %s\n", sWrong ? "FAILED" : "ok");
    return sWrong != 0;
}
