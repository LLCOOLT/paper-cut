/* The clipboard for a native test (pause_text_test.c): the text the test puts there, NULL none */
#ifndef FAKE_SDL_CLIPBOARD_H
#define FAKE_SDL_CLIPBOARD_H
extern const char* gFakeClip;
char* fakeClipCopy(void);
#define SDL_HasClipboardText() (gFakeClip != 0 && gFakeClip[0] != '\0')
#define SDL_GetClipboardText() fakeClipCopy()
#endif
