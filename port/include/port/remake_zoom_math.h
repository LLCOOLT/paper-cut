#ifndef PORT_REMAKE_ZOOM_MATH_H
#define PORT_REMAKE_ZOOM_MATH_H
/* The sums of the remake look's zoom of the paper moves (remake_zoom_pc.c), alone, so that a small native program can
 * check them (tools/port/remake_zoom_test.c). Screen units: -1 to 1 across the picture, up positive. */

#define ZOOM_TALLEST 0.4f /* (port: our own choice) never so close that Mario fills more of the picture's height */
#define ZOOM_FOLLOW 0.12f /* (port: our own choice) how much of the way the zoom's height goes a frame */

/* the GameCube's zoom: from none to `zoom` by `weight` (camdrv.c) */
static inline float zoomScale(float weight, float zoom) {
    weight = weight < 0.0f ? 0.0f : weight > 1.0f ? 1.0f : weight;
    return 1.0f + weight * (zoom - 1.0f);
}

/* the same held back where Mario stands large already (tall: his part of the picture's height without a zoom) */
static inline float zoomHeld(float scale, float tall) {
    const float most = tall * scale > ZOOM_TALLEST ? ZOOM_TALLEST / tall : scale;
    return most < 1.0f ? 1.0f : most;
}

/* the part of the picture that is blown up to all of it: its middle and half its size (1: the whole picture) */
typedef struct ZoomWindow {
    float x, y, half;
} ZoomWindow;

/* scale: how much larger all is drawn; x, y: the point to close in on. Never outside the picture */
static inline ZoomWindow zoomWindow(float scale, float x, float y) {
    ZoomWindow w;
    float room;
    w.half = scale > 1.0f ? 1.0f / scale : 1.0f;
    room = 1.0f - w.half;
    w.x = x > room ? room : x < -room ? -room : x;
    w.y = y > room ? room : y < -room ? -room : y;
    return w;
}

/* share of w (1 all of it, 0 the whole picture) */
static inline ZoomWindow zoomBlend(ZoomWindow w, float share) {
    w.x *= share;
    w.y *= share;
    w.half = 1.0f + (w.half - 1.0f) * share;
    return w;
}

/* a perspective projection that shows only w. wide: how much the frame squeezes x after it (1 at 4:3) */
static inline void zoomProjection(float p[4][4], ZoomWindow w, float wide) {
    const float s = 1.0f / w.half;
    p[0][0] *= s;
    p[0][2] = s * (p[0][2] + w.x / wide);
    p[1][1] *= s;
    p[1][2] = s * (p[1][2] + w.y);
}

/* view, such that the projection `plain` shows a place of it where `zoomed` shows it of the view itself */
static inline void zoomView(float plain[4][4], float zoomed[4][4], float view[3][4], float out[3][4]) {
    int r, k; /* (the depth row stays, so out may be view) */
    for (r = 0; r < 2; r++) {
        const float s = zoomed[r][r] / plain[r][r], z = (zoomed[r][2] - plain[r][2]) / plain[r][r];
        for (k = 0; k < 4; k++) {
            out[r][k] = s * view[r][k] + z * view[2][k];
        }
    }
    for (k = 0; k < 4; k++) {
        out[2][k] = view[2][k];
    }
}
#endif
