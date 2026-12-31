#ifndef PORT_DISC_IMAGE_H
#define PORT_DISC_IMAGE_H

/* Is a disc image whole? A copy that stopped early (to a phone, a card, a network folder) has its header and its file
 * list, which stand near the start, so it opens as the game, and only the files past the cut are missing: the game came
 * to one hours later and ended there. The image's own tables say where it must reach (port/src/common/disc_image_pc.c):
 *   .iso, .gcm   the end of the last file in the disc's file list
 *   .rvz, .wia   the file's length, kept in its header (Dolphin refuses one of another length too)
 *   .gcz         the end of its last block
 * Others: 0, not known here (.ciso says so itself when it's opened). Used by disc_aurora.c when an image is added,
 * listed and opened; tests/port/disc_image_test.c. */

#ifdef __cplusplus
extern "C" {
#endif

/* size bytes at at into out: 1 when all of them came */
typedef int (*PortDiscImageRead)(void* user, unsigned long long at, void* out, unsigned size);

/* The length the image must have at least; 0 when its kind doesn't say, or the tables make no sense */
unsigned long long portDiscImageEnd(PortDiscImageRead read, void* user);

#ifdef __cplusplus
}
#endif

#endif
