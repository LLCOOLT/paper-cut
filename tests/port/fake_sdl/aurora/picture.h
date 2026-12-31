/* (SDL.h) the shown picture read back, for a native test in any build (lent_story_test plays it) */
#ifndef FAKE_AURORA_PICTURE_H
#define FAKE_AURORA_PICTURE_H
typedef void (*AuroraPictureCallback)(void* user, const unsigned char* rgba, unsigned int width, unsigned int height);
int aurora_capture_picture(AuroraPictureCallback callback, void* user);
#endif
