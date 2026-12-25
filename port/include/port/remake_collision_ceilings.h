/* A room's ceilings from its remake collision file (port/src/common/remake_collision_pc.c), for the Spring Jump
 * ceilings (port/spring_ceiling.h). */
#pragma once
#include <stddef.h>
#ifdef __cplusplus
extern "C" {
#endif
/* the faces of the file's ceiling parts placed by fit (scale, x, y, z, turn: the room's row), 9 floats a face, front
 * out, and each face's part number; returns the count, *faces and *parts malloc'd. Any thread */
int portRemakeColCeilings(const unsigned char* data, size_t size, const float fit[5], float** faces, int** parts);
#ifdef __cplusplus
}
#endif
