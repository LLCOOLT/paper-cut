/* The sums of the remake look's move zoom (port/include/port/remake_zoom_math.h), without the game:
 * clang -O1 -I port/include tools/port/remake_zoom_test.c -o zoomtest && ./zoomtest */
#include "port/remake_zoom_math.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int bad;

static void near_(const char* what, float got, float want, float by) {
    if (!(fabsf(got - want) <= by)) {
        if (bad++ < 20) {
            printf("FAIL %s: %.5f, not %.5f\n", what, got, want);
        }
    }
}

int main(void) {
    /* how much each shape of frame squeezes the game's x: 4:3, 16:9, 21:9 (narrower ones show the 4:3 frame) */
    static const float kWide[] = {1.0f, 1.2666667f / (16.0f / 9.0f), 1.2666667f / (21.0f / 9.0f)};
    float s, x, y, t;
    int i;
    near_("no weight", zoomScale(0.0f, 2.0f), 1.0f, 0.0f);
    near_("the tube's", zoomScale(0.4f, 2.0f), 1.4f, 1e-6f);
    for (t = 0.02f; t < 1.0f; t += 0.01f) { /* Mario never past his share of the picture through the zoom, no step */
        const float k = zoomHeld(1.4f, t), next = zoomHeld(1.4f, t + 0.001f);
        if (k < 1.0f || k > 1.4f || (k > 1.0f && k * t > ZOOM_TALLEST + 1e-4f) || fabsf(next - k) > 0.01f) {
            printf("FAIL held at %.2f: %.3f\n", t, k);
            bad++;
        }
    }
    for (i = 0; i < 3; i++) {
        for (s = 1.0f; s <= 2.0f; s += 0.05f) {
            for (x = -1.6f; x <= 1.6f; x += 0.2f) {
                for (y = -1.6f; y <= 1.6f; y += 0.2f) {
                    const float w = kWide[i], f = 1.0f / tanf(12.5f * 3.14159265f / 180.0f), z = -700.0f;
                    const ZoomWindow v = zoomWindow(s, x, y);
                    float p[4][4], px, py;
                    memset(p, 0, sizeof(p));
                    p[0][0] = f / 1.2666667f, p[1][1] = f, p[3][2] = -1.0f;
                    near_("inside, across", fmaxf(fabsf(v.x) + v.half, 1.0f), 1.0f, 1e-5f);
                    near_("inside, up", fmaxf(fabsf(v.y) + v.half, 1.0f), 1.0f, 1e-5f);
                    if (fabsf(x) <= 1.0f && fabsf(y) <= 1.0f) { /* he is still in the picture */
                        near_("Mario kept, across", fmaxf(fabsf(x - v.x) - v.half, 0.0f), 0.0f, 1e-5f);
                        near_("Mario kept, up", fmaxf(fabsf(y - v.y) - v.half, 0.0f), 0.0f, 1e-5f);
                    }
                    zoomProjection(p, v, w);
                    /* the point at the window's corner comes out at the picture's */
                    px = (v.x + v.half) * -z * 1.2666667f / (f * w);
                    py = (v.y + v.half) * -z / f;
                    near_("corner x", w * (p[0][0] * px + p[0][2] * z) / -z, 1.0f, 1e-3f);
                    near_("corner y", (p[1][1] * py + p[1][2] * z) / -z, 1.0f, 1e-3f);
                    { /* the view as drawn: a plain lens on it lands where the zoomed one does on the view */
                        float plain[4][4] = {{0}}, view[3][4] = {{0.8f, 0, 0.6f, 10}, {0, 1, 0, -40}, {-0.6f, 0, 0.8f, -650}};
                        float d[3][4], c[3], e[3];
                        int r;
                        plain[0][0] = f / 1.2666667f, plain[1][1] = f;
                        zoomView(plain, p, view, d);
                        for (r = 0; r < 3; r++) {
                            c[r] = view[r][0] * 90 + view[r][1] * 30 + view[r][2] * -60 + view[r][3];
                            e[r] = d[r][0] * 90 + d[r][1] * 30 + d[r][2] * -60 + d[r][3];
                        }
                        near_("as drawn x", plain[0][0] * e[0] / -e[2], (p[0][0] * c[0] + p[0][2] * c[2]) / -c[2], 1e-4f);
                        near_("as drawn y", plain[1][1] * e[1] / -e[2], (p[1][1] * c[1] + p[1][2] * c[2]) / -c[2], 1e-4f);
                    }
                }
            }
        }
    }
    printf(bad ? "zoom: %d wrong\n" : "zoom: ok\n", bad);
    return bad != 0;
}
