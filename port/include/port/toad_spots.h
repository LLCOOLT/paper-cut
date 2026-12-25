/* Paper Cut's mode hosts: the Toads it places around the world for its modes (the guide, the stagehand, the Pit's
 * attendant, the Glitz Pit's clerk...) wear spots of their own colour, one per host, so a player can tell them from
 * the game's own red-spotted Toads at a glance. Only the cap's red spots change: their hue turned, made
 * at load from the disc's (or the remake's) own pixels; the model stays c_kinopio, so nothing keyed by the model
 * name sees a difference. $TTYD_TOAD_SPOTS=0 leaves every Toad red (a debug switch). (port/src/common/toad_spots_pc.c) */
#ifndef PORT_TOAD_SPOTS_H
#define PORT_TOAD_SPOTS_H

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_TOAD_SPOTS_NONE (-1000.0f)

/* The spots' hue turn (degrees) for pose poseId, a mode host's Toad drawn now; PORT_TOAD_SPOTS_NONE for any other
 * pose. Also remembers the host for portToadSpotsDrawn. */
float portToadSpotsHueFor(int poseId);
/* Its value scale (1 most; the magenta a little deeper, apart from Toadette's pink), for the host portToadSpotsHueFor
 * last found. */
float portToadSpotsValueFor(void);
/* r, g, b (0..1) in place: a spot's red turned by hue degrees and its value scaled; anything else (the cap's white,
 * the face, the vest, the outline) left as it is. Returns 1 when it changed the colour. */
int portToadSpotsShift(float* r, float* g, float* b, float hue, float value);
/* The host portToadSpotsHueFor last found was drawn with its spots coloured, in the remake look (remake 1) or the
 * game look (0): logged once a room per host and look ("[toadspots] ..."). */
void portToadSpotsDrawn(int remake);

/* The game look (src/driver/animdrv.c): the pose about to be drawn and its model's file name, then each of its
 * textures (a CMPR one of a host's Toad comes back as a recoloured copy). */
void portToadSpotsPose(const void* pose, const char* file);
const void* portToadSpotsTex(const void* data, int width, int height, int fmt);

/* The remake look (port/settings/hd/remake_3d.cpp): this char draw's spot hue and value, set after
 * portRemake3dCharTint (which clears them). */
void portRemake3dToadHue(float hue, float value);

#ifdef __cplusplus
}
#endif

#endif
