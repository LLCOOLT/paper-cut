// Day and night (Graphics > Remaster and light; port/include/port/daynight.h): the settings' rows and the pass the
// look is drawn in. The game's side (which rooms, the hour, the look for it, eased) is
// port/src/aurora/daynight_aurora.c.
//
// The pass is one full-screen triangle over the 3D scene, under the HUD (as Remaster's, rt_lighting.cpp's): Aurora's
// resolve_pass snapshots the colour and depth, aurora_scene_view gives the projection the draws used. Per pixel, in
// this order: the sun's colour and strength, the dark parts' tint (by brightness: the shadows go violet or blue while
// the lit parts keep the light's colour), saturation, the sky's light into the darkest parts (so night keeps the
// picture's shapes), the sky (far pixels above the horizon, by the view's direction in the world: recoloured toward
// the night sky with their own shading kept, so clouds stay clouds), haze on far things, the low sun's glow along the
// horizon (screened, strongest at it), the warm lit things kept (bright, saturated yellows and oranges: windows,
// lamps, fires, coins), and stars (fixed on the sky's directions, so they stay put as the camera follows Mario; only
// where the sky is clear). Without a depth snapshot (a device without them) only the colour parts are drawn. Where
// the device refuses the pass the rows go for the run. Draw-only.
#include <aurora/gfx.hpp>
#include "port/worker_pipelines.h"
#include <aurora/scene.h>
#include <webgpu/webgpu_cpp.h>

#include <SDL3/SDL_log.h>

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <mutex>

#include "port/daynight.h"
#include "port/safe_graphics.h"
#include "port/settings.h"

namespace {

// --- the settings ---

constexpr const char* kModes[] = {"Off", "Real time", "Cycle"};
constexpr const char* kLengths[] = {"12 minutes", "24 minutes", "48 minutes", "2 hours"};

bool sUnsupported = false; // no custom draws or the device refused the pass: nothing drawn for the run

int* sMode;
int* sShow;
int* sForm;
int shownMode() { return !portSafeGraphicsAtStart() && !sUnsupported; }
int shownLength() { return shownMode() && sMode != nullptr && *sMode == 2; }
// (the on-screen time and its form: Real time and Cycle; setting and freezing the hour: Cycle only, Real time
// being the world's clock)
int shownClock() { return shownMode() && sMode != nullptr && *sMode != 0; }
int shownForm() { return shownClock() && sShow != nullptr && *sShow != 0; }

// Set the time: the cycle's hour, as the chosen Clock names it (a choice of other settings: daynight_shift, or
// the held minute while frozen; port/src/common/daynight_sleep_pc.c)
const char* const kHours12[] = {"12 AM", "1 AM",  "2 AM",  "3 AM",  "4 AM",  "5 AM",  "6 AM",  "7 AM",
                                "8 AM",  "9 AM",  "10 AM", "11 AM", "12 PM", "1 PM",  "2 PM",  "3 PM",
                                "4 PM",  "5 PM",  "6 PM",  "7 PM",  "8 PM",  "9 PM",  "10 PM", "11 PM"};
const char* const kHours24[] = {"00:00", "01:00", "02:00", "03:00", "04:00", "05:00", "06:00", "07:00",
                                "08:00", "09:00", "10:00", "11:00", "12:00", "13:00", "14:00", "15:00",
                                "16:00", "17:00", "18:00", "19:00", "20:00", "21:00", "22:00", "23:00"};
int getHour() {
  portSettingsSetChoices("daynight_set_hour", sForm != nullptr && *sForm == 1 ? kHours24 : kHours12, 24);
  const int h = static_cast<int>(portDayNightCycleHour());
  return h < 0 ? 0 : h > 23 ? 23 : h;
}
void setHour(int h) { portDayNightSetCycleHour(h); }

constexpr const char* kForms[] = {"12-hour", "24-hour"};

// the on-screen time's frame hook (daynight_clock_aurora.c) is added from the pass, once the game runs

const bool sAdded = [] {
  sMode = portSettingsDeclare("daynight", 0, 0, 2);
  portSettingsDeclare("daynight_length", 1, 0, 3);
  portSettingsDeclare("daynight_test_hour", 0, 0, 97); // (tests: daynight.h)
  portSettingsDeclare("daynight_freeze", 0, 0, 1);
  portSettingsDeclare("daynight_frozen_at", 0, 0, 1439);
  sShow = portSettingsDeclare("daynight_clock", 1, 0, 1);
  sForm = portSettingsDeclare("daynight_clock_form", 0, 0, 1);
  portSettingsAddChoice("Graphics", "Day and night",
                        "Outdoor places get morning, sunset and starry night; houses and battles get a softer light to match. "
                        "Real time follows your clock; Cycle runs a day in the Day length. Only the look: places with "
                        "their own time of day keep it.",
                        0, "daynight", kModes, 3,
                        "day night cycle time of day sunset dusk dawn evening stars clock lighting");
  portSettingsAddChoice("Graphics", "Day length",
                        "How long one day lasts with Day and night's Cycle, from sunrise to sunrise. A night's sleep "
                        "moves it on 8 hours.",
                        0,
                        "daynight_length", kLengths, 4, "day night cycle speed length minutes hours");
  portSettingsAddChoiceOf("Graphics", "Set the time",
                          "Moves Cycle's day to this hour now; it runs on from there. Real time always keeps "
                          "your clock's.",
                          0, "daynight_set_hour", getHour, setHour, kHours12, 24,
                          "day night cycle set time hour clock change noon midnight morning evening");
  portSettingsAddToggle("Graphics", "Freeze time",
                        "Cycle's hour stays where it is until this is off, then runs on from there. A night's "
                        "sleep doesn't move it either. Not in Real time.",
                        0, "daynight_freeze", "day night cycle freeze stop pause hold time hour");
  portSettingsAddToggle("Graphics", "Show the time",
                        "The hour, small at the top right in the field, with a sun or a moon. Hidden in battles, "
                        "menus, scenes and places with their own time.",
                        0, "daynight_clock", "day night clock show time hour hud display watch");
  portSettingsAddChoice("Graphics", "Clock",
                        "How the time reads: 7:30 PM or 19:30.", 0, "daynight_clock_form", kForms, 2,
                        "day night clock 12 24 hour am pm time format military");
  portSettingsSetShown("daynight_length", shownLength);
  portSettingsSetShown("daynight_set_hour", shownLength);
  portSettingsSetShown("daynight_freeze", shownLength);
  portSettingsSetShown("daynight_clock", shownClock);
  portSettingsSetShown("daynight_clock_form", shownForm);
  return true;
}();

// --- the pass ---

constexpr int TileColumns = 32, TileRows = 16;

struct Uniforms {
  float invProj[16]; // rows: view (homogeneous) = invProj * (ndc, depth, 1)
  float rot0[4];     // the view's rotation, rows (world -> view)
  float rot1[4];
  float rot2[4];
  float viewport[4]; // left, top, width, height (target pixels)
  float target[4];   // width, height, depth range min, max
  float light[4];    // rgb, the look's share
  float shadow[4];   // rgb, saturation
  float lift[4];     // rgb, haze
  float glow[4];     // rgb, amount
  float sky[4];      // rgb, amount
  float misc[4];     // keep, stars, reversed Z (1/0), depth (1/0)
  float focus[4];    // the camera's target's distance, debug view (1/0), the near things' share, the Great Tree (2)
  float eye[4];      // (the Great Tree) the camera in the world, how many boxes
  float models[PORT_DAYNIGHT_MODELS][4]; // (rot0's w of them) characters and things: the middle in the view, radius
  float boxes[PORT_DAYNIGHT_BOXES * 2][4]; // the room's own blue things: least and most corner in the world
  // which of the models (bits 0-127) and boxes (128-191) can lie in each column of the picture, then in each row
  uint32_t tiles[(TileColumns + TileRows) * 2][4];
};
static_assert(sizeof(Uniforms) % 16 == 0 && sizeof(Uniforms) <= 16384); // (the smallest limit a phone may have)
static_assert(PORT_DAYNIGHT_MODELS == 128 && PORT_DAYNIGHT_BOXES == 64 && TileColumns == 32 && TileRows == 16); // (the
                                                                                                    // shader's)

struct Payload {
  aurora::gfx::Range uniforms;
  WGPUTextureView color; // referenced (AddRef'd); released by the draw
  WGPUTextureView depth; // the depth snapshot, or the colour's again where there is none (then unread)
};

constexpr const char* kShader = R"(
struct U {
  inv_proj: mat4x4f,
  rot0: vec4f,
  rot1: vec4f,
  rot2: vec4f,
  viewport: vec4f,
  tgt: vec4f,
  light: vec4f,
  shadow: vec4f,
  lift: vec4f,
  glow: vec4f,
  sky: vec4f,
  misc: vec4f,
  focus: vec4f,
  eye: vec4f,
  models: array<vec4f, 128>,
  boxes: array<vec4f, 128>,
  tiles: array<vec4u, 96>,
};
@group(0) @binding(0) var<uniform> u: U;
@group(0) @binding(1) var color_tex: texture_2d<f32>;
@group(0) @binding(2) var depth_tex: texture_2d<f32>;

struct VsOut {
  @builtin(position) pos: vec4f,
};

@vertex
fn vs_main(@builtin(vertex_index) i: u32) -> VsOut {
  let uv = vec2f(f32((i << 1u) & 2u), f32(i & 2u));
  var o: VsOut;
  o.pos = vec4f(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, 0.0, 1.0);
  return o;
}

fn far_depth(d: f32) -> bool {
  return select(d >= 0.99999, d <= 0.00001, u.misc.z > 0.5);
}

// (rows uploaded as vec4s: v * M is M (row-major) times v)
fn view_at(px: vec2f, d: f32) -> vec3f {
  let ndc = vec2f((px.x - u.viewport.x) / u.viewport.z * 2.0 - 1.0,
                  1.0 - (px.y - u.viewport.y) / u.viewport.w * 2.0);
  let z = (d - u.tgt.z) / max(u.tgt.w - u.tgt.z, 1e-6);
  let h = vec4f(ndc, z, 1.0) * u.inv_proj;
  return h.xyz / h.w;
}

// the direction through a pixel, in the world (the view's rotation undone)
fn world_dir(px: vec2f) -> vec3f {
  let v = normalize(view_at(px, mix(u.tgt.z, u.tgt.w, 0.5)));
  return normalize(u.rot0.xyz * v.x + u.rot1.xyz * v.y + u.rot2.xyz * v.z);
}

fn luma(c: vec3f) -> f32 {
  return dot(c, vec3f(0.299, 0.587, 0.114));
}

// how far a pixel is: 0 near .. 1 the sky and the far scenery
// (the stage's depth: the backdrop, the sky and far scenery, stands well behind what the camera looks at)
fn farness_at(px: vec2f, d: f32) -> f32 {
  if (far_depth(d)) {
    return 1.0;
  }
  let z = -view_at(px, d).z;
  let f = u.focus.x;
  return smoothstep(f * 1.35, f * 2.3, z);
}

// the open sky's colour, for the stars: blue is its strongest part by a margin, it is a colour, not a grey (a
// cloud's white, its grey or blue-grey shading and its dotted edge are greys; a window's glass is a pale cyan, its
// blue no stronger than its green; hills, trees and buildings aren't blue), and its blue is bright (Fahr Outpost's
// slate mountains are as blue but darker than the darkest sky, Hooktail Castle's). Any depth of blue: Glitzville's
// deep sky as Petal Meadows' light one.
fn open_sky_colour(c: vec3f) -> f32 {
  let mx = max(c.r, max(c.g, c.b));
  let mn = min(c.r, min(c.g, c.b));
  let sat = (mx - mn) / max(mx, 1e-3);
  // (blue ahead of red by a margin and not behind green by more than a hair: a teal sky as Rogueport's harbour's
  // counts, a green wall or a grey doesn't)
  return smoothstep(0.08, 0.14, c.b - c.r) * smoothstep(-0.09, -0.04, c.b - c.g) * smoothstep(0.18, 0.26, sat) *
         smoothstep(0.47, 0.53, c.b);
}

// how much the surface at a pixel lies flat, facing up (0 upright .. 1 flat)
fn facing_up(p: vec2i) -> f32 {
  let k = i32(round(2.0 * u.viewport.w / 480.0));
  let hi = vec2i(u.viewport.xy + u.viewport.zw) - vec2i(1);
  let sx = select(k, -k, p.x + k > hi.x); // (inside the picture)
  let qx = p + vec2i(sx, 0);
  let qy = max(p - vec2i(0, k), vec2i(u.viewport.xy));
  let d0 = textureLoad(depth_tex, p, 0).r;
  let dx = textureLoad(depth_tex, qx, 0).r;
  let dy = textureLoad(depth_tex, qy, 0).r;
  if (far_depth(d0) || far_depth(dx) || far_depth(dy) || qy.y == p.y) {
    return 0.0;
  }
  let a = view_at(vec2f(p) + vec2f(0.5), d0);
  var n = cross(view_at(vec2f(qx) + vec2f(0.5), dx) - a, view_at(vec2f(qy) + vec2f(0.5), dy) - a);
  n = n * select(1.0, -1.0, dot(n, a) > 0.0); // (toward the camera)
  let nw = normalize(u.rot0.xyz * n.x + u.rot1.xyz * n.y + u.rot2.xyz * n.z + vec3f(0.0, 0.0, 1e-9));
  return smoothstep(0.6, 0.8, nw.y);
}

// the stars' place: the open sky at the pixel and all around it. A ring of samples a few game pixels out and
// another further on must each be far (the backdrop), the sky's colour and near the pixel's own colour (the sky's
// painted dots and its gradient are close; a cloud's edge, a hill's line, a roof or a window frame are not): so no
// star lands on a cloud, on its edge or in a gap between its puffs, on far hills, buildings or glass. And the sky
// stands up: a far surface that faces up at the camera is the sea or a river (as deep a blue as Glitzville's sky,
// high in the picture when the camera is low), never the sky (a painted backdrop faces the camera; a dome's top
// faces down).
fn open_sky(p: vec2i, c: vec3f) -> f32 {
  let d0 = textureLoad(depth_tex, p, 0).r;
  var m = farness_at(vec2f(p) + vec2f(0.5), d0) * open_sky_colour(c);
  if (m <= 0.0) {
    return 0.0;
  }
  let gp = u.viewport.w / 480.0; // (a game pixel)
  let lo = vec2i(u.viewport.xy);
  let hi = vec2i(u.viewport.xy + u.viewport.zw) - vec2i(1);
  if (!far_depth(d0)) {
    let k = i32(round(4.0 * gp));
    let qx = clamp(p + vec2i(k, 0), lo, hi);
    let qy = clamp(p - vec2i(0, k), lo, hi);
    let dx = textureLoad(depth_tex, qx, 0).r;
    let dy = textureLoad(depth_tex, qy, 0).r;
    if (!far_depth(dx) && !far_depth(dy) && qx.x != p.x && qy.y != p.y) {
      let a = view_at(vec2f(p) + vec2f(0.5), d0);
      var n = cross(view_at(vec2f(qx) + vec2f(0.5), dx) - a, view_at(vec2f(qy) + vec2f(0.5), dy) - a);
      n = n * select(1.0, -1.0, dot(n, a) > 0.0); // (toward the camera)
      let nw = normalize(u.rot0.xyz * n.x + u.rot1.xyz * n.y + u.rot2.xyz * n.z + vec3f(0.0, 0.0, 1e-9));
      m *= 1.0 - smoothstep(0.5, 0.7, nw.y);
    }
  }
  for (var i = 0; i < 16; i++) {
    let ring = select(3.0, 8.0, i >= 8);
    let a = f32(i) * 0.7853982 + select(0.0, 0.3926991, i >= 8);
    let q = clamp(p + vec2i(round(vec2f(cos(a), sin(a)) * ring * gp)), lo, hi);
    let cq = textureLoad(color_tex, q, 0).rgb;
    let dq = textureLoad(depth_tex, q, 0).r;
    let diff = max(abs(cq.r - c.r), max(abs(cq.g - c.g), abs(cq.b - c.b)));
    m = min(m, farness_at(vec2f(q) + vec2f(0.5), dq) * open_sky_colour(cq) * (1.0 - smoothstep(0.1, 0.2, diff)));
  }
  return m;
}

// the Great Tree: 1 on a character or a thing that was drawn (daynight_aurora.c's lists; flat paper facing the camera, so
// less deep than wide) or on one of the room's own blue things
// Only those that can lie at the pixel are asked (tiles)
fn on_model(px: vec2f, at: vec3f, c: vec3f) -> f32 {
  let tile = vec2i(clamp((px - u.viewport.xy) / u.viewport.zw, vec2f(0.0), vec2f(0.9999)) * vec2f(32.0, 16.0));
  let near_models = u.tiles[tile.x * 2] & u.tiles[64 + tile.y * 2];
  for (var w = 0; w < 4; w++) {
    var bits = near_models[w];
    while (bits != 0u) {
      let m = u.models[w * 32 + i32(firstTrailingBit(bits))];
      bits &= bits - 1u;
      let d = (at - m.xyz) / m.w * vec3f(1.0, 1.0, 1.25);
      if (dot(d, d) < 1.0) {
        return 1.0;
      }
    }
  }
  // (their paint is blue or lilac: the pale leaves hanging before them are as green as they are blue)
  if (c.b - c.g < 0.08) {
    return 0.0;
  }
  let ray = u.rot0.xyz * at.x + u.rot1.xyz * at.y + u.rot2.xyz * at.z; // (from the camera)
  let w = ray + u.eye.xyz;
  let near_boxes = u.tiles[tile.x * 2 + 1] & u.tiles[65 + tile.y * 2];
  for (var w32 = 0; w32 < 2; w32++) {
    var bits = near_boxes[w32];
    while (bits != 0u) {
      let i = w32 * 32 + i32(firstTrailingBit(bits));
      bits &= bits - 1u;
      let lo = u.boxes[i * 2];
      let hi = u.boxes[i * 2 + 1].xyz;
      if (all(w > lo.xyz) && all(w < hi)) {
        return 1.0;
      }
      if (lo.w > 0.5) { // (seen through it)
        let safe = select(ray, vec3f(1e-3), abs(ray) < vec3f(1e-3));
        let t0 = (lo.xyz - u.eye.xyz) / safe;
        let t1 = (hi - u.eye.xyz) / safe;
        let a = min(t0, t1);
        let b = max(t0, t1);
        let near = max(a.x, max(a.y, a.z));
        if (near > 0.0 && near < 1.0 && near <= min(b.x, min(b.y, b.z))) {
          return 1.0;
        }
      }
    }
  }
  return 0.0;
}

fn hash2(p: vec2f) -> vec2f {
  let q = vec2f(dot(p, vec2f(127.1, 311.7)), dot(p, vec2f(269.5, 183.3)));
  return fract(sin(q) * 43758.5453);
}

@fragment
fn fs_main(in: VsOut) -> @location(0) vec4f {
  let p = vec2i(in.pos.xy);
  let col = textureLoad(color_tex, p, 0);
  let vp = vec4f(u.viewport.xy, u.viewport.xy + u.viewport.zw);
  if (in.pos.x < vp.x || in.pos.y < vp.y || in.pos.x >= vp.z || in.pos.y >= vp.w) {
    return col;
  }
  let c = col.rgb;
  let l0 = luma(c);

  // how far: 0 near .. 1 the sky and the far scenery
  var farness = 0.0;
  var up = 0.0;
  var dir = vec3f(0.0, 0.0, 1.0);
  let depthy = u.misc.w > 0.5;
  if (depthy) {
    let d = textureLoad(depth_tex, p, 0).r;
    farness = farness_at(in.pos.xy, d);
    dir = world_dir(in.pos.xy);
    up = dir.y;
  }

  // the sun: its colour and strength; the dark parts' tint; the colours' strength
  var g = c * u.light.rgb;
  g *= mix(u.shadow.rgb, vec3f(1.0), smoothstep(0.04, 0.55, l0));
  g = max(mix(vec3f(luma(g)), g, u.shadow.w), vec3f(0.0));
  // the sky's light into the darkest parts
  g += u.lift.rgb * (1.0 - smoothstep(0.0, 0.45, luma(g)));

  let mx = max(c.r, max(c.g, c.b));
  let mn = min(c.r, min(c.g, c.b));
  let sat = (mx - mn) / max(mx, 1e-3);
  var sky_mask = 0.0;
  var lamp = 0.0; // (the Great Tree) a lamp's own light
  var kept = 1.0;
  if (depthy) {
    // the sky: the far layer's blue and its clouds (the game's skies are painted backdrops, mostly below the true
    // horizon of a camera that looks down: told by colour, not direction), its own shading kept
    // (a sky's blue is light and soft; the sea's and a river's is deep and strong: water keeps its own colour, the
    // light and the low sun's glow on it, never the sky's)
    let blue = smoothstep(0.02, 0.15, c.b - max(c.r, c.g) * 0.85) * smoothstep(0.38, 0.5, l0) *
               smoothstep(0.18, 0.3, c.r);
    let cloud = smoothstep(0.72, 0.9, l0) * (1.0 - smoothstep(0.1, 0.25, sat));
    // (the upper part of the picture: water far below, a river under a bridge, is no sky)
    let v = clamp((in.pos.y - u.viewport.y) / u.viewport.w, 0.0, 1.0);
    sky_mask = farness * max(blue, cloud) * (1.0 - smoothstep(0.5, 0.75, v));
    if (u.focus.w > 1.5) {
      // (the Great Tree: its sky is painted blue seen between the trunks, at any depth, no far layer of its own: told
      // by colour, but never on a character or a thing, whose blue is its own; all else takes the hour's light alike,
      // the white leaves and bushes as the people)
      sky_mask = max(blue, smoothstep(0.08, 0.25, c.b - max(c.r, c.g) * 0.9) * smoothstep(0.12, 0.25, c.b)) *
                 smoothstep(0.04, 0.12, c.b - c.r); // (a pale sky, but no plain white)
      sky_mask = max(sky_mask, cloud * smoothstep(0.5, 1.0, farness)); // (a white cloud far behind)
      // (a lit yellow lamp among the trunks stays lit: high in the picture, over the gold of the floor)
      lamp = smoothstep(0.65, 0.85, c.r) * smoothstep(0.5, 0.65, c.g) * smoothstep(0.25, 0.45, c.r - c.b) *
             (1.0 - smoothstep(0.35, 0.5, v));
      if (sky_mask + lamp > 0.0 && on_model(in.pos.xy, view_at(in.pos.xy, textureLoad(depth_tex, p, 0).r), c) > 0.5) {
        sky_mask = 0.0;
        lamp = 0.0;
      }
      // (the pond lies flat: water keeps its own blue under the hour's light, with some of the sky in it. High in the
      // picture only a deep blue: pale leaves are drawn over a flat top with no depth of their own)
      if (sky_mask > 0.0) {
        sky_mask *= 1.0 - 0.6 * facing_up(p) * max(smoothstep(0.4, 0.6, sat), smoothstep(0.4, 0.5, v));
      }
      kept = lamp;
      farness = max(farness, sky_mask);
    }
    g = mix(g, u.sky.rgb * (0.55 + 0.9 * l0), u.sky.w * sky_mask);
    // the rest of the far layer (hills, far buildings) toward the sky's colour
    // (deep, strong blue is water: the sea, a river; it keeps its own hue, only its light parts, the foam and the
    // glints, catching the low sun)
    let water = smoothstep(0.45, 0.65, sat) * smoothstep(0.05, 0.2, c.b - max(c.r, c.g));
    g = mix(g, u.sky.rgb * (0.7 + 0.6 * l0) + g * 0.35,
            u.lift.w * farness * (1.0 - sky_mask) * 0.6 * (1.0 - 0.85 * water));
    // the low sun: on the far layer, strongest low on the screen, near the hills' line; screened
    let gl = u.glow.rgb * (u.glow.w * farness * mix(0.45, 1.0, smoothstep(0.0, 0.6, v)) *
                           mix(1.0, 0.8 * smoothstep(0.25, 0.85, l0), water));
    g = vec3f(1.0) - (vec3f(1.0) - g) * (vec3f(1.0) - clamp(gl, vec3f(0.0), vec3f(1.0)));
    // stars: fixed on the view's directions in the world (they stay put as the camera follows Mario), only on the
    // open sky (open_sky: never a cloud, far hills, buildings or glass), in the upper part of the picture
    var star_mask = 0.0;
    if (u.misc.y > 0.0 || u.focus.y > 1.5) {
      let az = atan2(dir.x, dir.z);
      let el = asin(clamp(up, -1.0, 1.0));
      let cell = 0.035;
      let id = floor(vec2f(az, el) / cell);
      let h = hash2(id);
      if (h.x > 0.55 || u.focus.y > 1.5) {
        let at = (id + vec2f(0.2) + 0.6 * hash2(id + vec2f(17.0, 5.0))) * cell;
        // the star's angular size: about a game pixel and a half, whatever the resolution
        let pxa = length(world_dir(in.pos.xy + vec2f(1.0, 0.0)) - dir) * (u.viewport.w / 480.0);
        let r = max(pxa * 1.4, 1e-5);
        let dd = length(vec2f((az - at.x) * cos(el), el - at.y));
        if (dd < r || u.focus.y > 1.5) {
          star_mask = open_sky(p, c) * (1.0 - smoothstep(0.5, 0.75, v));
          let b = (0.35 + 0.65 * h.y * h.y) * u.misc.y * star_mask;
          g += vec3f(0.86, 0.9, 1.0) * ((1.0 - smoothstep(r * 0.35, r, dd)) * b);
        }
      }
    }
    if (u.focus.y > 1.5) {
      // ($TTYD_DAYNIGHT_DEBUG=2: the game's picture, red where stars may show)
      return vec4f(mix(c, vec3f(1.0, 0.0, 0.0), 0.75 * star_mask), col.a);
    }
  }

  if (u.focus.y > 0.5) {
    // ($TTYD_DAYNIGHT_DEBUG=1: how far (red), the sky (green), the view's height (blue, 0.5 the horizon))
    return vec4f(farness, sky_mask, clamp(0.5 + up * 2.0, 0.0, 1.0), col.a);
  }
  // the warm lit things keep their light: bright, saturated yellows and oranges
  let warm = smoothstep(0.35, 0.6, c.g / max(c.r, 1e-3)) * (1.0 - smoothstep(0.7, 0.95, c.b / max(c.g, 1e-3))) *
             step(c.b, c.r);
  let keep = kept * u.misc.x * smoothstep(0.86, 0.98, mx) * smoothstep(0.35, 0.6, sat) * warm;
  g = mix(g, c, keep);

  // (a room seen indoors: only what is far, the sky through its windows)
  let share = u.light.w * mix(farness, 1.0, u.focus.z) * (1.0 - lamp);
  return vec4f(clamp(mix(c, g, share), vec3f(0.0), vec3f(1.0)), col.a);
}
)";

aurora::gfx::DrawTypeId sDrawType = aurora::gfx::InvalidDrawType;

// (render worker)
std::mutex sPipelineMutex;
wgpu::BindGroupLayout sLayout;
wgpu::ShaderModule sModule;

bool invert4(const float* m, float* out) {
  float inv[16];
  inv[0] = m[5] * m[10] * m[15] - m[5] * m[11] * m[14] - m[9] * m[6] * m[15] + m[9] * m[7] * m[14] +
           m[13] * m[6] * m[11] - m[13] * m[7] * m[10];
  inv[4] = -m[4] * m[10] * m[15] + m[4] * m[11] * m[14] + m[8] * m[6] * m[15] - m[8] * m[7] * m[14] -
           m[12] * m[6] * m[11] + m[12] * m[7] * m[10];
  inv[8] = m[4] * m[9] * m[15] - m[4] * m[11] * m[13] - m[8] * m[5] * m[15] + m[8] * m[7] * m[13] +
           m[12] * m[5] * m[11] - m[12] * m[7] * m[9];
  inv[12] = -m[4] * m[9] * m[14] + m[4] * m[10] * m[13] + m[8] * m[5] * m[14] - m[8] * m[6] * m[13] -
            m[12] * m[5] * m[10] + m[12] * m[6] * m[9];
  inv[1] = -m[1] * m[10] * m[15] + m[1] * m[11] * m[14] + m[9] * m[2] * m[15] - m[9] * m[3] * m[14] -
           m[13] * m[2] * m[11] + m[13] * m[3] * m[10];
  inv[5] = m[0] * m[10] * m[15] - m[0] * m[11] * m[14] - m[8] * m[2] * m[15] + m[8] * m[3] * m[14] +
           m[12] * m[2] * m[11] - m[12] * m[3] * m[10];
  inv[9] = -m[0] * m[9] * m[15] + m[0] * m[11] * m[13] + m[8] * m[1] * m[15] - m[8] * m[3] * m[13] -
           m[12] * m[1] * m[11] + m[12] * m[3] * m[9];
  inv[13] = m[0] * m[9] * m[14] - m[0] * m[10] * m[13] - m[8] * m[1] * m[14] + m[8] * m[2] * m[13] +
            m[12] * m[1] * m[10] - m[12] * m[2] * m[9];
  inv[2] = m[1] * m[6] * m[15] - m[1] * m[7] * m[14] - m[5] * m[2] * m[15] + m[5] * m[3] * m[14] +
           m[13] * m[2] * m[7] - m[13] * m[3] * m[6];
  inv[6] = -m[0] * m[6] * m[15] + m[0] * m[7] * m[14] + m[4] * m[2] * m[15] - m[4] * m[3] * m[14] -
           m[12] * m[2] * m[7] + m[12] * m[3] * m[6];
  inv[10] = m[0] * m[5] * m[15] - m[0] * m[7] * m[13] - m[4] * m[1] * m[15] + m[4] * m[3] * m[13] +
            m[12] * m[1] * m[7] - m[12] * m[3] * m[5];
  inv[14] = -m[0] * m[5] * m[14] + m[0] * m[6] * m[13] + m[4] * m[1] * m[14] - m[4] * m[2] * m[13] -
            m[12] * m[1] * m[6] + m[12] * m[2] * m[5];
  inv[3] = -m[1] * m[6] * m[11] + m[1] * m[7] * m[10] + m[5] * m[2] * m[11] - m[5] * m[3] * m[10] -
           m[9] * m[2] * m[7] + m[9] * m[3] * m[6];
  inv[7] = m[0] * m[6] * m[11] - m[0] * m[7] * m[10] - m[4] * m[2] * m[11] + m[4] * m[3] * m[10] +
           m[8] * m[2] * m[7] - m[8] * m[3] * m[6];
  inv[11] = -m[0] * m[5] * m[11] + m[0] * m[7] * m[9] + m[4] * m[1] * m[11] - m[4] * m[3] * m[9] -
            m[8] * m[1] * m[7] + m[8] * m[3] * m[5];
  inv[15] = m[0] * m[5] * m[10] - m[0] * m[6] * m[9] - m[4] * m[1] * m[10] + m[4] * m[2] * m[9] +
            m[8] * m[1] * m[6] - m[8] * m[2] * m[5];
  const float det = m[0] * inv[0] + m[1] * inv[4] + m[2] * inv[8] + m[3] * inv[12];
  if (std::fabs(det) < 1e-20f) {
    return false;
  }
  for (int i = 0; i < 16; ++i) {
    out[i] = inv[i] / det;
  }
  return true;
}

// the pipeline for the pass it draws in (its attachments), made once per layout (main thread:
// port/worker_pipelines.h; its error scopes turn a refused pipeline's draw off)
wgpu::RenderPipeline pipelineBuild(const wgpu::Device& dev, const aurora::gfx::RenderTargetLayout& lay, int) {
  std::unique_lock lock{sPipelineMutex};
  if (!sLayout) {
    const wgpu::BindGroupLayoutEntry entries[] = {
        {.binding = 0,
         .visibility = wgpu::ShaderStage::Fragment,
         .buffer = {.type = wgpu::BufferBindingType::Uniform, .minBindingSize = sizeof(Uniforms)}},
        {.binding = 1,
         .visibility = wgpu::ShaderStage::Fragment,
         .texture = {.sampleType = wgpu::TextureSampleType::UnfilterableFloat,
                     .viewDimension = wgpu::TextureViewDimension::e2D}},
        {.binding = 2,
         .visibility = wgpu::ShaderStage::Fragment,
         .texture = {.sampleType = wgpu::TextureSampleType::UnfilterableFloat,
                     .viewDimension = wgpu::TextureViewDimension::e2D}},
    };
    const wgpu::BindGroupLayoutDescriptor layoutDesc{
        .label = "Day and night bind group layout",
        .entryCount = 3,
        .entries = entries,
    };
    sLayout = dev.CreateBindGroupLayout(&layoutDesc);
    wgpu::ShaderSourceWGSL source{};
    source.code = kShader;
    const wgpu::ShaderModuleDescriptor moduleDesc{.nextInChain = &source, .label = "Day and night"};
    sModule = dev.CreateShaderModule(&moduleDesc);
  }
  wgpu::ColorTargetState targets[aurora::gfx::MaxColorAttachments]{};
  const uint32_t count = std::max<uint32_t>(lay.colorAttachmentCount, 1);
  for (uint32_t i = 0; i < count && i < aurora::gfx::MaxColorAttachments; ++i) {
    targets[i].format = lay.colorAttachments[i].format;
    // the colour, not its alpha (the game's destination alpha); other attachments as they are
    targets[i].writeMask = i == aurora::gfx::SceneColorAttachmentIndex
                               ? wgpu::ColorWriteMask::Red | wgpu::ColorWriteMask::Green | wgpu::ColorWriteMask::Blue
                               : wgpu::ColorWriteMask::None;
  }
  const wgpu::FragmentState fragment{
      .module = sModule,
      .entryPoint = "fs_main",
      .targetCount = count,
      .targets = targets,
  };
  const wgpu::PipelineLayoutDescriptor pipelineLayoutDesc{.bindGroupLayoutCount = 1, .bindGroupLayouts = &sLayout};
  const auto pipelineLayout = dev.CreatePipelineLayout(&pipelineLayoutDesc);
  wgpu::DepthStencilState depth{
      .format = lay.depthStencilFormat,
      .depthWriteEnabled = wgpu::OptionalBool::False,
      .depthCompare = wgpu::CompareFunction::Always,
  };
  const wgpu::RenderPipelineDescriptor desc{
      .label = "Day and night",
      .layout = pipelineLayout,
      .vertex = {.module = sModule, .entryPoint = "vs_main"},
      .primitive = {.topology = wgpu::PrimitiveTopology::TriangleList},
      .depthStencil = lay.depthStencilFormat != wgpu::TextureFormat::Undefined ? &depth : nullptr,
      .multisample = {.count = std::max<uint32_t>(lay.sampleCount, 1), .mask = UINT32_MAX},
      .fragment = &fragment,
  };
  lock.unlock();
  return dev.CreateRenderPipeline(&desc);
}
wpipe::Cache sPipelineCache{"daynight", pipelineBuild};

// (render worker) the pass: the snapshots and uniforms bound, a full-screen triangle
void draw(const aurora::gfx::DrawContext& ctx, const wgpu::RenderPassEncoder& pass, const void* data, size_t size,
          void*) {
  if (size != sizeof(Payload)) {
    return;
  }
  Payload payload;
  std::memcpy(&payload, data, sizeof(payload));
  const auto color = wgpu::TextureView::Acquire(payload.color);
  const auto depth = wgpu::TextureView::Acquire(payload.depth);
  const auto pipeline = sPipelineCache.get(ctx);
  if (!pipeline || !color || !depth) {
    return;
  }
  const wgpu::BindGroupEntry entries[] = {
      {.binding = 0, .buffer = ctx.uniformBuffer, .offset = payload.uniforms.offset, .size = sizeof(Uniforms)},
      {.binding = 1, .textureView = color},
      {.binding = 2, .textureView = depth},
  };
  const wgpu::BindGroupDescriptor bindDesc{.layout = sLayout, .entryCount = 3, .entries = entries};
  const auto bindGroup = ctx.device.CreateBindGroup(&bindDesc);
  pass.SetPipeline(pipeline);
  pass.SetBindGroup(0, bindGroup, 0, nullptr);
  pass.Draw(3);
}

void unsupported(const char* why) {
  if (!sUnsupported) {
    SDL_Log("daynight: day and night isn't supported here (%s): off for this run", why);
  }
  sUnsupported = true;
}

std::atomic<bool> sNoDepth{false};

// marks a thing of the Great Tree's lists (bit `bit`) in the columns and rows of the picture it can cover, from the
// corners of a box around it in the view: a pixel elsewhere needn't ask it (the shader's on_model). Never too few: all
// of them for what reaches the camera
void markTiles(Uniforms& u, const float* proj, const float (*corners)[3], int bit) {
  float lo[2] = {1e9f, 1e9f}, hi[2] = {-1e9f, -1e9f};
  bool whole = false;
  for (int i = 0; i < 8; ++i) {
    const float* v = corners[i];
    float clip[4];
    for (int r = 0; r < 4; ++r) {
      clip[r] = proj[r * 4] * v[0] + proj[r * 4 + 1] * v[1] + proj[r * 4 + 2] * v[2] + proj[r * 4 + 3];
    }
    if (!(clip[3] > 1.f)) {
      whole = true;
      break;
    }
    const float at[2] = {0.5f + 0.5f * clip[0] / clip[3], 0.5f - 0.5f * clip[1] / clip[3]};
    for (int k = 0; k < 2; ++k) {
      lo[k] = std::min(lo[k], at[k]);
      hi[k] = std::max(hi[k], at[k]);
    }
  }
  const int counts[2] = {TileColumns, TileRows};
  for (int k = 0; k < 2; ++k) {
    // (a little wider, two of the game's lines, for rounding)
    const int count = counts[k];
    const int from = whole ? 0 : static_cast<int>(std::floor(std::clamp(lo[k] - 0.004f, -1.f, 2.f) * count));
    const int to = whole ? count - 1 : static_cast<int>(std::floor(std::clamp(hi[k] + 0.004f, -1.f, 2.f) * count));
    for (int t = std::max(from, 0); t <= std::min(to, count - 1); ++t) {
      u.tiles[(k == 0 ? t : TileColumns + t) * 2 + bit / 128][bit / 32 % 4] |= 1u << (bit % 32);
    }
  }
}

} // namespace

extern "C" int portDayNightAvailable(void) { return !sUnsupported; }

// gameplus.cpp's portSettingWhyLocked: the row stays, greyed, and says why it can't be on (its page was empty before:
// a player's report, 12-29)
extern "C" const char* portDayNightWhyLocked(const int* value) {
  if (value == nullptr || value != sMode || shownMode()) {
    return nullptr;
  }
  return portSafeGraphicsAtStart()
             ? "Safe graphics is on, so this stays off. Turn Safe graphics off, then start the game again."
             : "This device's graphics driver can't draw it, so it stays off.";
}

extern "C" void portDayNightDraw(const PortDayNightParams* params) {
  static const bool sRefuse = std::getenv("TTYD_DAYNIGHT_REFUSE") != nullptr; // (tests: a device that can't)
  if (sPipelineCache.refused() || sRefuse) {
    unsupported("the device refused its shader");
  }
  if (sUnsupported || params == nullptr) {
    return;
  }
  if (sDrawType == aurora::gfx::InvalidDrawType) {
    sDrawType = aurora::gfx::register_draw_type({.label = "Day and night", .draw = draw});
    if (sDrawType == aurora::gfx::InvalidDrawType) {
      unsupported("no custom draws");
      return;
    }
  }
  AuroraSceneView view;
  if (!aurora_scene_view(&view) || view.viewport[2] < 1.f || view.viewport[3] < 1.f) {
    return; // (no frame: not this time)
  }
  Uniforms u{};
  if (!invert4(view.proj, u.invProj)) {
    return;
  }
  const bool wantDepth = !sNoDepth.load(std::memory_order_relaxed);
  aurora::gfx::ResolvedTargets targets;
  if (!aurora::gfx::resolve_pass({.color = true, .depth = wantDepth, .normal = false}, targets) || !targets.color) {
    return;
  }
  const bool haveDepth = wantDepth && targets.depth;
  if (wantDepth && !targets.depth) {
    SDL_Log("daynight: no depth snapshots on this device: the sky, haze and stars are left out");
    sNoDepth = true;
  }
  for (int r = 0; r < 3; ++r) {
    float* row = r == 0 ? u.rot0 : r == 1 ? u.rot1 : u.rot2;
    row[0] = params->rot[r * 3 + 0];
    row[1] = params->rot[r * 3 + 1];
    row[2] = params->rot[r * 3 + 2];
  }
  const int models = params->models != nullptr ? std::clamp(params->modelCount, 0, PORT_DAYNIGHT_MODELS) : 0;
  for (int i = 0; i < models; ++i) {
    const float* m = params->models[i];
    std::memcpy(u.models[i], m, sizeof(u.models[0]));
    float corners[8][3];
    for (int k = 0; k < 8; ++k) {
      for (int a = 0; a < 3; ++a) {
        corners[k][a] = m[a] + (((k >> a) & 1) != 0 ? m[3] : -m[3]);
      }
    }
    markTiles(u, view.proj, corners, i);
  }
  u.rot0[3] = static_cast<float>(models);
  const int boxes = params->boxes != nullptr ? std::clamp(params->boxCount, 0, PORT_DAYNIGHT_BOXES) : 0;
  for (int i = 0; i < boxes; ++i) {
    const float(*box)[4] = &params->boxes[i * 2];
    std::memcpy(u.boxes[i * 2], box, sizeof(u.boxes[0]) * 2);
    float corners[8][3];
    for (int k = 0; k < 8; ++k) {
      const float d[3] = {box[k & 1][0] - params->eye[0], box[(k >> 1) & 1][1] - params->eye[1],
                          box[(k >> 2) & 1][2] - params->eye[2]};
      for (int r = 0; r < 3; ++r) {
        corners[k][r] = params->rot[r * 3] * d[0] + params->rot[r * 3 + 1] * d[1] + params->rot[r * 3 + 2] * d[2];
      }
    }
    markTiles(u, view.proj, corners, PORT_DAYNIGHT_MODELS + i);
  }
  static const bool sTellLists = std::getenv("TTYD_DAYNIGHT_OBJS") != nullptr;
  if (sTellLists && params->panes > 1.5f) { // (tests: how long the lists get)
    static int sMost[2];
    if (models > sMost[0] || boxes > sMost[1]) {
      sMost[0] = std::max(sMost[0], models);
      sMost[1] = std::max(sMost[1], boxes);
      std::printf("[daynight] lists: %d characters and things, %d blue things\n", models, boxes);
      std::fflush(stdout);
    }
  }
  std::memcpy(u.eye, params->eye, sizeof(params->eye));
  u.eye[3] = static_cast<float>(boxes);
  std::memcpy(u.viewport, view.viewport, sizeof(u.viewport));
  u.target[0] = static_cast<float>(targets.width);
  u.target[1] = static_cast<float>(targets.height);
  u.target[2] = view.depthRange[0];
  u.target[3] = view.depthRange[1];
  std::memcpy(u.light, params->light, sizeof(params->light));
  u.light[3] = params->weight;
  std::memcpy(u.shadow, params->shadow, sizeof(params->shadow));
  u.shadow[3] = params->saturation;
  std::memcpy(u.lift, params->lift, sizeof(params->lift));
  u.lift[3] = params->haze;
  std::memcpy(u.glow, params->glow, sizeof(params->glow));
  u.glow[3] = params->glowAmount;
  std::memcpy(u.sky, params->sky, sizeof(params->sky));
  u.sky[3] = params->skyAmount;
  u.misc[0] = params->keep;
  u.misc[1] = params->stars;
  u.misc[2] = view.reversedZ ? 1.f : 0.f;
  u.misc[3] = haveDepth ? 1.f : 0.f;
  u.focus[0] = params->focus;
  u.focus[2] = params->nearShare;
  u.focus[3] = params->panes;
  static const int sDebug = [] {
    const char* e = std::getenv("TTYD_DAYNIGHT_DEBUG");
    return e == nullptr ? 0 : e[0] == '1' ? 1 : e[0] == '2' ? 2 : 0;
  }();
  u.focus[1] = static_cast<float>(sDebug);
  {
    static bool sTold;
    if (!sTold) {
      sTold = true;
      std::printf("[daynight] pass drawn (depth %s)\n", haveDepth ? "yes" : "no");
      std::fflush(stdout);
    }
    static bool sStarsTold;
    if (!sStarsTold && haveDepth && params->stars > 0.f) {
      sStarsTold = true;
      std::printf("[daynight] stars: only on the open sky\n");
      std::fflush(stdout);
    }
  }
  Payload payload{};
  payload.uniforms = aurora::gfx::push_uniform(reinterpret_cast<const uint8_t*>(&u), sizeof(u));
  if (payload.uniforms.size == 0) {
    aurora::gfx::take_push_full(); // (the frame's uniforms are full: left out, not the game's next draw)
    return;
  }
  payload.color = targets.color.Get();
  payload.depth = haveDepth ? targets.depth.Get() : targets.color.Get();
  wgpuTextureViewAddRef(payload.color);
  wgpuTextureViewAddRef(payload.depth);
  if (!aurora::gfx::push_custom_draw(sDrawType, &payload, sizeof(payload))) {
    wgpuTextureViewRelease(payload.color);
    wgpuTextureViewRelease(payload.depth);
  }
}
