#ifndef PORT_SPRING_CEILING_H
#define PORT_SPRING_CEILING_H
/* Spring Jump ceilings, as the remake has them (Settings > Remake rules > Field, "remake_spring_ceiling", off by
 * default; port/src/common/spring_ceiling_pc.c).
 *
 * In the GameCube game a Spring Jump in a roofed room often seems to fly Mario off the top of the screen: most rooms
 * have a ceiling of their own, but the camera stays on the floor and the bump happens out of the shot; some have
 * nothing over him at all. In the remake he visibly bonks a roof within the jump's reach and floats back down, the
 * camera on him. With the setting on: where the GameCube has nothing over Mario, a Spring Jump that would pass the
 * room's roof bonks it with the game's own ceiling bump (mot_jabara's quake, poses and slow fall), and the camera
 * follows Mario up for a bump at the top of the shot, the GameCube's own ceilings' too. The roofs are read on the
 * player's device: from the linked remake's collision, or without it from what the GameCube room itself draws. A few
 * rooms have a roof of our own (spring_ceiling_pc.c kOurs). Where the roof is higher than the jump reaches he rises and falls as ever. A GameCube ceiling or object over Mario within
 * its own jump's reach always comes first. */
#ifdef __cplusplus
extern "C" {
#endif

/* the setting (0 off) and its key */
int portSpringCeiling(void);
const char* portSpringCeilingKey(void);

/* mapdrv.c, a map loaded (group 0: the room): with the setting on, its roofs are read ahead on a thread */
void portSpringCeilingRoom(const char* map, int group);

/* one roof: a box in the room (world x and z) and its underside's height */
typedef struct PortSpringRoof {
    float x0, x1, z0, z1;
    float y;
} PortSpringRoof;
/* spring_ceiling_rooms_pc.cpp: the room's roofs from the linked remake (-1: none linked); Load starts reading them */
void portSpringRoofsLoad(const char* map);
int portSpringRoofs(const char* map, const PortSpringRoof** out);
/* the roofs a part's faces make (9 floats a face, front out): its flat undersides by height, minArea and up */
int portSpringRoofsOf(const float* faces, int count, float minArea, PortSpringRoof* out, int cap);
/* a part the GameCube room draws (driver/mapdrv.h MapObject, its room's vcd table): its triangles in the room, 9
 * floats a face, front out (malloc'd, NULL with none); returns the count */
struct MapObject;
struct MapVcdTable;
int portMapDrawnFaces(const struct MapObject* obj, const struct MapVcdTable* vcd, float** out);
/* $TTYD_SPRING_CEILING_CHECK (tests): reads and counts every room's */
void portSpringRoofsCheck(void);

/* mot_jabara.c, as the Spring Jump leaves the floor: picks the roof over Mario for this jump, if any. Logs
 * "[spring ceiling] <map>: roof at y <y> over the floor at <f>: in reach" (or "out of reach", or "the GameCube's
 * own ceiling at y <y> comes first") */
void portSpringCeilingLaunch(void);
/* mot_jabara.c, each frame of the rise with no GameCube ceiling met: 1 when Mario's head meets this jump's roof,
 * *footY then the height Mario stops at (under it). Logs "[spring ceiling] <map>: bonk at y <y> (roof <r>)" */
int portSpringCeilingReached(float* footY);

/* mot_jabara.c, the ceiling bump's first frame (this rule's roof or the GameCube's own): the camera follows Mario up when the bump is at the top of the shot or over it (the GameCube's camera stays on the
 * floor and the bump happens off the screen; the remake's keeps him in view). Logs "[spring ceiling] <map>: the bump
 * at y <y>, the camera follows" */
void portSpringCeilingBump(void);

#ifdef __cplusplus
}
#endif

#endif
