#ifndef PORT_UNIT_GREY_H
#define PORT_UNIT_GREY_H
/* A fighter whose turn is over, drawn by a GameCube-made model beside the remake's (a linked partner, a brother's
 * friend, a costume's hat): his pictures, palettes and vertex colours as grey copies while his draw lasts
 * (port/remake_unit_look.h), so all of the players' side goes grey alike. Everything else is passed through.
 * port/src/aurora/unit_grey_aurora.c; the headless build draws nothing. */
#if defined(TARGET_PC) && defined(TTYD_BACKEND_AURORA)
#include <dolphin/gx.h>
#ifdef __cplusplus
extern "C" {
#endif
GXTexObj* portUnitGreyObj(GXTexObj* obj);                       /* the picture about to be loaded */
void* portUnitGreyTlut(void* data, int fmt, int n);             /* a palette of n entries */
const GXColor* portUnitGreyColors(const GXColor* colors, int n); /* a model's vertex colours, all of them */
void portUnitGreyForget(void);                                  /* the fight is over: the copies let go */
#ifdef __cplusplus
}
#endif
#else
#define portUnitGreyObj(obj) (obj)
#define portUnitGreyTlut(data, fmt, n) (data)
#define portUnitGreyColors(colors, n) (colors)
#define portUnitGreyForget() ((void)0)
#endif
#endif
