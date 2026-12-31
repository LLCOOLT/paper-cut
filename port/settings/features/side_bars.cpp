// The side bars at work (ballot #83; Display tab, Screen page): where the picture has bars beside it (a 4:3 picture
// on a wide window, a phone held long), they show what is useful instead of black: the party's HP and FP at the
// left, the area's map and the Trouble taken at the right. Drawn in the game's look, behind every Paper Cut window.
// With the theatre frame on (port/include/port/theatre_frame.h) the cards hang on its curtains as playbills: below
// its swag and clear of its gold trim at the picture's edge (portTheatreFrameInsets), so neither covers the other.
//
// The party and the map are read from the second screen's snapshot (port/include/port/companion.h, filled a few
// times a second while this shows: portCompanionWant), the Trouble from the Notes page's (port/include/port/qol.h).
// The counters of what the file has collected ("side_bar_counters") stand at each bar's foot, below those cards.
// A bar too narrow for its card shows nothing; the cards never sit under the touch controls (portTouchDiscs): each
// bar's card ends above the highest circle in it, and shows nothing when that leaves too little.
// Logs "[side-bars] ..." once as they first show.
#include "port/area_maps.h"
#include "port/companion.h"
#include "port/discover.h"
#include "port/gameplus.h"
#include "port/overlay_place.h"
#include "port/qol.h"
#include "port/settings.h"
#include "port/theatre_frame.h"
#include "port/tr.h"
#include "port/ui_kit.h"
#ifdef PORT_TOUCH_OVERLAY
#include "port/touch_overlay.h"
#endif

#include <imgui.h>
#include "../game_look.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstdio>
#include <cstring>

namespace {

int* sOn;
int* sCounters; // 0 off, 1 this room's, 2 this area's, 3 the whole game's (GitHub #160)
PortCompanionSnapshot sSnap;

// All of it the game's own pictures: the party and the counters are the status bar's (statuswindow.c: its banners, faces,
// digits and slash), the place and the Trouble stand in the game's white window in its font, solid (see-through over a
// black bar it was a grey box of nobody's), and the map's rooms are the game's small tiles (the corner map's,
// port/settings/features/explore_aids.cpp).
constexpr ImU32 kWindow = IM_COL32(255, 255, 255, 255);
constexpr ImU32 kInk = IM_COL32(0, 0, 0, 255);
constexpr ImU32 kDim = IM_COL32(0x50, 0x50, 0x50, 255);   // a box's heading (port/ui_kit.h PORT_UI_HEAD)
constexpr ImU32 kFaint = IM_COL32(0, 0, 0, 90);
constexpr ImU32 kTile = IM_COL32(0xFA, 0xF8, 0xF0, 255);  // a key's face (PORT_UI_KEY)
constexpr ImU32 kTileEdge = IM_COL32(0x80, 0x80, 0x80, 255);
constexpr ImU32 kUnseen = IM_COL32(0xD8, 0xD4, 0xC8, 255); // (the corner map's)
constexpr ImU32 kHere = IM_COL32(0xFF, 0xE8, 0x90, 255);  // the chosen tile's cream (PORT_UI_CHOSEN)
constexpr ImU32 kStar = IM_COL32(0xE8, 0xB8, 0x28, 255);

// a 2D unit of the game's (its picture 480 of them high) in window pixels
float unitPx(const float pic[4]) { return pic[3] > 0.f ? pic[3] / 480.f : 1.f; }

// the lowest a card in [x0, x1] may reach (window points, y down): above the touch controls' highest circle there
float clearBottom(float x0, float x1, float bottom) {
#ifdef PORT_TOUCH_OVERLAY
  float d[64][3];
  const int n = portTouchDiscs(&d[0][0], 64);
  for (int i = 0; i < n; i++) {
    if (d[i][0] + d[i][2] > x0 && d[i][0] - d[i][2] < x1) {
      bottom = std::min(bottom, d[i][1] - d[i][2] - 8.f);
    }
  }
#else
  (void)x0;
  (void)x1;
#endif
  return bottom;
}

// one of the status bar's pictures, its middle at (cx, cy), z times the size it has there; its width (0: none yet)
float hudPicture(ImDrawList* dl, int id, float cx, float cy, float z, ImU32 tint = IM_COL32_WHITE) {
  int iw = 0, ih = 0;
  const ImTextureID tex = id >= 0 && gamelook::ready() ? gamelook::icon(id, &iw, &ih) : ImTextureID{};
  if (tex == ImTextureID{} || iw <= 0 || ih <= 0) {
    return 0.f;
  }
  const float w = z * static_cast<float>(iw), h = z * static_cast<float>(ih);
  dl->AddImage(tex, ImVec2(cx - w * 0.5f, cy - h * 0.5f), ImVec2(cx + w * 0.5f, cy + h * 0.5f), ImVec2(0.f, 0.f),
               ImVec2(1.f, 1.f), tint);
  return w;
}

// a row of the status bar (statuswindow.c's alwaysDt and numDisp), w wide from x with its middle at cy: the banner, the
// face or thing on its left end, now in its big digits up to 4 left of the banner's middle, the slash 16 right of it,
// most in its small ones up to 62; what stands on the row a little over the banner's foot, as there
constexpr float kRowLeft = 90.f, kRowRight = 78.f, kRowHigh = 40.f;
float rowHeight(float w) { return w * kRowHigh / (kRowLeft + kRowRight); }
void hudFoot(ImDrawList* dl, int id, float cx, float foot, float z, ImU32 tint = IM_COL32_WHITE) {
  int iw = 0, ih = 0;
  if (id >= 0 && gamelook::ready() && gamelook::icon(id, &iw, &ih) != ImTextureID{} && ih > 0) {
    hudPicture(dl, id, cx, foot - z * 0.5f * static_cast<float>(ih), z, tint);
  }
}
void hudRow(ImDrawList* dl, float x, float cy, float w, int banner, int face, int now, int most,
            ImU32 tint = IM_COL32_WHITE) {
  const float z = w / (kRowLeft + kRowRight), cx = x + kRowLeft * z, foot = cy + 20.f * z;
  int iw = 0, ih = 0, hpw = 0, hph = 0;
  // (the blue and green banners are longer: every row's as long as the HP's)
  if (banner >= 0 && gamelook::ready() && gamelook::icon(portUiHudIcon(PORT_UI_HUD_HP), &hpw, &hph) != ImTextureID{}) {
    if (const ImTextureID tex = gamelook::icon(banner, &iw, &ih); tex != ImTextureID{}) {
      const float bw = 0.5f * z * static_cast<float>(hpw), bh = z * static_cast<float>(ih);
      dl->AddImage(tex, ImVec2(cx - bw, foot - bh), ImVec2(cx + bw, foot));
    }
  }
  if (face >= 0 && gamelook::ready() && gamelook::icon(face, &iw, &ih) != ImTextureID{} && ih > 0) {
    hudPicture(dl, face, cx - 70.f * z, cy, z * std::min(1.f, kRowHigh / static_cast<float>(ih)));
  }
  float at = -4.f;
  for (int n = std::max(now, 0);; n /= 10, at -= 20.f) {
    hudFoot(dl, portUiHudIcon(PORT_UI_HUD_DIGIT + n % 10), cx + at * z, foot - 4.f * z, z, tint);
    if (n < 10) {
      break;
    }
  }
  hudFoot(dl, portUiHudIcon(PORT_UI_HUD_SLASH), cx + 16.f * z, foot - 6.f * z, z);
  at = 62.f;
  for (int n = std::max(most, 0);; n /= 10, at -= 16.f) {
    hudFoot(dl, portUiHudIcon(PORT_UI_HUD_DIGIT_SMALL + n % 10), cx + at * z, foot - 5.f * z, z, tint);
    if (n < 10) {
      break;
    }
  }
}

// the area's map cropped round Mario's room: that room, the rooms next to it on the grid and the ones its ways
// lead to; out-of-area ways from them kept. A bar is too narrow for a whole area (Rogueport's is 9 rooms across).
// The whole map when Mario's room isn't on it.
void cropView(const PortAreaView& v, PortAreaView& out) {
  int here = -1;
  for (int i = 0; i < v.roomCount; i++) {
    here = v.rooms[i].here ? i : here;
  }
  if (here < 0) {
    out = v;
    return;
  }
  bool keep[PORT_AREA_VIEW_ROOMS] = {};
  const PortAreaViewRoom& h = v.rooms[here];
  for (int i = 0; i < v.roomCount; i++) {
    keep[i] = std::abs(v.rooms[i].x - h.x) <= 1 && std::abs(v.rooms[i].y - h.y) <= 1;
  }
  for (int l = 0; l < v.linkCount; l++) {
    if (v.links[l].b >= 0 && (v.links[l].a == here || v.links[l].b == here)) {
      keep[v.links[l].a] = keep[v.links[l].b] = true;
    }
  }
  int index[PORT_AREA_VIEW_ROOMS];
  int minX = 1 << 20, minY = 1 << 20, maxX = -(1 << 20), maxY = -(1 << 20);
  for (int i = 0; i < v.roomCount; i++) {
    if (keep[i]) {
      minX = std::min(minX, v.rooms[i].x);
      maxX = std::max(maxX, v.rooms[i].x);
      minY = std::min(minY, v.rooms[i].y);
      maxY = std::max(maxY, v.rooms[i].y);
    }
  }
  out = v;
  out.roomCount = 0;
  out.linkCount = 0;
  out.visited = 0;
  for (int i = 0; i < v.roomCount; i++) {
    index[i] = -1;
    if (keep[i]) {
      index[i] = out.roomCount;
      PortAreaViewRoom r = v.rooms[i];
      r.x -= minX;
      r.y -= minY;
      out.visited += r.visited ? 1 : 0;
      out.rooms[out.roomCount++] = r;
    }
  }
  for (int l = 0; l < v.linkCount; l++) {
    PortAreaViewLink k = v.links[l];
    if (index[k.a] < 0 || (k.b >= 0 && index[k.b] < 0)) {
      continue; // (a way to a room cropped away)
    }
    k.a = index[k.a];
    k.b = k.b >= 0 ? index[k.b] : -1;
    out.links[out.linkCount++] = k;
  }
  out.width = maxX - minX + 1;
  out.height = maxY - minY + 1;
}

// the cropped map in a box w wide and at most maxH high at at: a tile a room (its number, "01" for gor_01; Mario's
// the chosen cream with his face; a room not visited yet faint), the ways between them (walked ones in ink, the rest
// the game's map dots), a gold dot where Star Pieces are still to find (with the tracker on); its height
float miniMap(ImDrawList* dl, const PortAreaView& v, ImVec2 at, float w, float maxH, float u) {
  if (v.roomCount == 0) {
    return 0.f;
  }
  const float cell = std::min({w / std::max(1, v.width), maxH / std::max(1, v.height), 70.f * u});
  const float card = cell * 0.7f;
  const float mapW = cell * v.width, mapH = cell * v.height;
  const ImVec2 o(at.x + std::max(0.f, (w - mapW) * 0.5f), at.y);
  auto centre = [&](const PortAreaViewRoom& r) { return ImVec2(o.x + (r.x + 0.5f) * cell, o.y + (r.y + 0.5f) * cell); };
  for (int i = 0; i < v.linkCount; i++) {
    const PortAreaViewLink& l = v.links[i];
    if (l.b < 0) {
      continue; // (ways out of the area: the Journal's map shows them)
    }
    const ImVec2 a = centre(v.rooms[l.a]), b = centre(v.rooms[l.b]);
    if (l.taken) {
      dl->AddLine(a, b, kInk, std::max(1.5f * u, cell * 0.06f));
    } else {
      const float dx = b.x - a.x, dy = b.y - a.y, len = std::max(1.f, std::sqrt(dx * dx + dy * dy));
      const float step = std::max(4.f * u, cell * 0.14f);
      for (float t = step * 0.5f; t < len; t += step) {
        dl->AddCircleFilled(ImVec2(a.x + dx * t / len, a.y + dy * t / len), std::max(0.9f * u, cell * 0.035f), kFaint,
                            8);
      }
    }
  }
  const float px = std::min(13.f * u, card * 0.42f);
  for (int i = 0; i < v.roomCount; i++) {
    const PortAreaViewRoom& r = v.rooms[i];
    const ImVec2 c = centre(r);
    const ImVec2 p0(c.x - card * 0.5f, c.y - card * 0.5f), p1(c.x + card * 0.5f, c.y + card * 0.5f);
    // (on the white window a white tile was no tile: an edge in the map's own grey, and a room seen a shade deeper)
    const float curve = std::max(3.f * u, card * 0.2f), line = std::max(1.f, 1.2f * u);
    gamelook::frame(dl, ImVec2(p0.x - line, p0.y - line), ImVec2(p1.x + line, p1.y + line), kTileEdge, curve);
    gamelook::frame(dl, p0, p1, r.here ? kHere : r.visited ? kTile : kUnseen, curve);
    if (r.here) {
      const float sz = std::min(card * 0.5f, 18.f * u);
      int iw = 0, ih = 0;
      const ImTextureID face =
          gamelook::ready() ? gamelook::icon(portUiHudIcon(PORT_UI_HUD_MARIO), &iw, &ih) : ImTextureID{};
      if (face != ImTextureID{} && iw > 0 && ih > 0) {
        const float fw = sz * static_cast<float>(iw) / static_cast<float>(ih);
        const ImVec2 f0(std::floor(c.x - fw * 0.5f), std::floor(c.y - sz * 0.5f));
        dl->AddImage(face, f0, ImVec2(f0.x + fw, f0.y + sz));
        continue;
      }
    }
    if (r.visited || r.here) {
      const char* us = std::strchr(r.map, '_');
      const char* label = us != nullptr ? us + 1 : r.map;
      const ImVec2 ts = gamelook::measure(px, label);
      gamelook::text(dl, ImVec2(std::floor(c.x - ts.x * 0.5f), std::floor(c.y - ts.y * 0.5f)), px, kInk, label);
    }
    if (r.pieces > 0 && portGameplus("collectible_tracker") != 0) {
      // (a gold dot at the tile's corner: Star Pieces still to find here; only with the Star Piece tracker on, so
      // Classic+ and its side bars give nothing away that the game doesn't)
      const ImVec2 s(p1.x - 2.f * u, p0.y + 2.f * u);
      dl->AddCircleFilled(s, 3.5f * u, kStar);
      dl->AddCircle(s, 3.5f * u, IM_COL32(0x90, 0x60, 0x10, 255), 0, std::max(1.f, 0.8f * u));
    }
  }
  return mapH;
}

// the left: Mario's HP and FP, the partner out's HP, as rows of the status bar
void partyRows(ImDrawList* dl, float x, float y, float w, float bottom) {
  const PortCompanionMember* mario = sSnap.memberCount > 0 ? &sSnap.members[0] : nullptr;
  const PortCompanionMember* partner = nullptr;
  for (int i = 1; i < sSnap.memberCount; i++) {
    partner = sSnap.members[i].out ? &sSnap.members[i] : partner;
  }
  const float row = rowHeight(w) * 1.05f;
  if (mario == nullptr || bottom - y < row * (partner != nullptr ? 3.f : 2.f)) {
    return;
  }
  const int hp = portUiHudIcon(PORT_UI_HUD_HP), fp = portUiHudIcon(PORT_UI_HUD_FP);
  hudRow(dl, x, y + row * 0.5f, w, hp, portUiHudIcon(PORT_UI_HUD_MARIO), mario->hp, mario->maxHp);
  hudRow(dl, x, y + row * 1.5f, w, fp, portUiHudIcon(PORT_UI_HUD_FP_ICON), sSnap.fp, sSnap.maxFp);
  if (partner != nullptr) {
    hudRow(dl, x, y + row * 2.5f, w, hp, portUiHudPartnerIcon(partner->id), partner->hp, partner->maxHp);
  }
}

// the right card: the place's name, its map, and the Trouble taken under it
void placeCard(ImDrawList* dl, float x, float y, float w, float bottom, float u) {
  const float pad = 10.f * u, px = 13.f * u;
  if (bottom - y < 70.f * u) {
    return;
  }
  char client[96] = "", contents[512] = "", clientShown[192] = "", contentsShown[1024] = "";
  const int taken = portNotesTroubleTaken();
  if (taken > 0) {
    portNotesTroubleText(taken, client, sizeof(client), contents, sizeof(contents));
    portTextFromGame(client, clientShown, sizeof(clientShown));
    portTextFromGame(contents, contentsShown, sizeof(contentsShown));
  }
  const float inner = w - 2.f * pad;
  float cy = y;
  if (sSnap.areaMap.roomCount > 0) {
    // (Mario's room and its neighbours only, drawn for the bar: big tiles with the room's number; the Journal's
    // whole-area map, portAreaMapDraw, is too fine for a bar this narrow)
    static PortAreaView v;
    cropView(sSnap.areaMap, v);
    const char* place = portAreaName(sSnap.areaMap.area);
    const char* name = place != nullptr ? place : sSnap.area;
    const float nameH = gamelook::measureWrapped(px, name, inner).y;
    const float share = taken > 0 ? (bottom - y) * 0.55f : bottom - y;
    const float room = std::max(40.f * u, share - 2.f * pad - nameH - 6.f * u);
    const float cell = std::min({inner / std::max(1, v.width), room / std::max(1, v.height), 70.f * u});
    const float mapH = cell * v.height;
    const float h = 2.f * pad + nameH + 6.f * u + mapH;
    gamelook::frame(dl, ImVec2(x, cy), ImVec2(x + w, cy + h), kWindow, 16.f * u);
    gamelook::textWrapped(dl, ImVec2(x + pad, cy + pad), px, kInk, name, inner);
    miniMap(dl, v, ImVec2(x + pad, cy + pad + nameH + 6.f * u), inner, room, u);
    cy += h + 8.f * u;
  }
  if (taken > 0 && cy + 60.f * u < bottom) {
    char head[256];
    std::snprintf(head, sizeof(head), "#%d %s", taken, clientShown);
    const float headH = gamelook::measureWrapped(px, head, inner).y;
    const float words = gamelook::measureWrapped(px * 0.92f, contentsShown, inner).y;
    const float h = std::min(bottom - cy, 2.f * pad + px * 1.2f + headH + 4.f * u + words);
    gamelook::frame(dl, ImVec2(x, cy), ImVec2(x + w, cy + h), kWindow, 16.f * u);
    dl->PushClipRect(ImVec2(x + 4.f * u, cy + 4.f * u), ImVec2(x + w - 4.f * u, cy + h - 6.f * u), true);
    float ty = cy + pad;
    gamelook::text(dl, ImVec2(x + pad, ty), px, kDim, portTr("Trouble taken"));
    ty += px * 1.2f;
    ty += gamelook::textWrapped(dl, ImVec2(x + pad, ty), px, kInk, head, inner).y + 4.f * u;
    gamelook::textWrapped(dl, ImVec2(x + pad, ty), px * 0.92f, kInk, contentsShown, inner);
    dl->PopClipRect();
  }
}

// the counters (GitHub #160): what the file has collected, a row of the status bar each with the thing's own picture in
// the face's place, the digits gold once all are found. They stand at the bar's foot, kinds' last the lowest, as many as
// fit below top (its first ones go first); returns what is left above them
float counters(ImDrawList* dl, const int* kinds, int count, float x, float w, float top, float bottom) {
  const float row = rowHeight(w) * 1.05f;
  float y = bottom;
  for (int i = count - 1; i >= 0; i--) {
    const int* c = sSnap.collected[kinds[i]];
    if (c[1] <= 0) {
      continue;
    }
    if (y - row < top) {
      break;
    }
    y -= row;
    const int icon = portCollectIcon(kinds[i]);
    hudRow(dl, x, y + row * 0.5f, w, portUiHudIcon(portCollectBanner(kinds[i])),
           icon >= 0 ? icon : portUiHudPartnerIcon(1), c[0], c[1],
           c[0] >= c[1] ? IM_COL32(0xFF, 0xE0, 0x50, 255) : IM_COL32_WHITE);
  }
  return y;
}

void overlay(int pageOpen) {
  if (ImGui::GetCurrentContext() == nullptr || sOn == nullptr) {
    return;
  }
  const ImVec2 size = ImGui::GetIO().DisplaySize;
  float pic[4];
  portViewEditorPicture(size.x, size.y, pic);
  const float u = unitPx(pic);
  const float minW = 100.f * u;
  const bool room = pic[0] >= minW && size.x - (pic[0] + pic[2]) >= minW;
  static int sReady;
  if (room && (++sReady % 60) == 1) {
    portDiscoverReady("side_bar_info"); // (its notice once the picture has bars wide enough)
    portDiscoverReady("side_bar_counters");
  }
  const bool counting = sCounters != nullptr && *sCounters != 0;
  const bool show = (*sOn != 0 || counting) && room && !pageOpen;
  portCompanionWant(show ? 1 : 0);
  if (!show) {
    return;
  }
  portCompanionCopy(&sSnap);
  if (sSnap.scene == 0) {
    return; // (the title, the file select: nothing of a game yet)
  }
  static bool sLogged;
  if (!sLogged) {
    sLogged = true;
    std::printf("[side-bars] showing: %.0f wide each side, %d in the party, map %s\n", pic[0], sSnap.memberCount,
                sSnap.areaMap.roomCount > 0 ? sSnap.areaMap.area : "none");
    std::fflush(stdout);
  }
  // (one see-through window over the whole screen, taking no input and never brought to the front: behind every
  // Paper Cut window, over the theatre's curtains on the background list)
  ImGui::SetNextWindowPos(ImVec2(0.f, 0.f));
  ImGui::SetNextWindowSize(size);
  ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.f, 0.f));
  ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.f);
  const bool open = ImGui::Begin("##side_bars", nullptr,
                                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoNav |
                                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBackground);
  ImGui::PopStyleVar(2);
  if (!open) {
    ImGui::End();
    return;
  }
  ImDrawList* dl = ImGui::GetWindowDrawList();
  const float gap = 12.f * u;
  float top = pic[1] + gap;
  float leftX = gap, leftW = pic[0] - 2.f * gap;
  float rightX = pic[0] + pic[2] + gap, rightW = size.x - rightX - gap;
  if (portTheatreFrameOn()) {
    // (the theatre frame's bars are the window's whole height, drawn as theatre_frame.cpp draws them: the cards
    // hang below its swag, their inner edges clear of its trim; each bar's own width, as the frame's)
    float swag = 0.f, trimL = 0.f, trimR = 0.f;
    portTheatreFrameInsets(pic[0], size.y, u, &swag, &trimL);
    top = std::max(top, swag + gap * 0.5f);
    leftW -= trimL;
    portTheatreFrameInsets(size.x - (pic[0] + pic[2]), size.y, u, &swag, &trimR);
    top = std::max(top, swag + gap * 0.5f);
    rightX += trimR;
    rightW -= trimR;
  }
  float leftEnd = clearBottom(0.f, pic[0], pic[1] + pic[3] - gap);
  float rightEnd = clearBottom(pic[0] + pic[2], size.x, pic[1] + pic[3] - gap);
  if (counting) {
    // (the counters first, the other cards in what they leave: the party's needs about 100 units, the place's more)
    static const int kLeft[] = {PORT_COLLECT_RECIPES, PORT_COLLECT_PIECES, PORT_COLLECT_SPRITES};
    static const int kRight[] = {PORT_COLLECT_BADGES, PORT_COLLECT_TATTLES};
    const float keepL = *sOn != 0 ? leftW * 0.95f : 0.f, keepR = *sOn != 0 ? 180.f * u : 0.f;
    leftEnd = counters(dl, kLeft, 3, std::floor(leftX), std::floor(leftW), top + keepL, leftEnd);
    rightEnd = counters(dl, kRight, 2, std::floor(rightX), std::floor(rightW), top + keepR, rightEnd);
    static int sSaid[PORT_COLLECT_KINDS][2];
    if (std::memcmp(sSaid, sSnap.collected, sizeof(sSaid)) != 0) {
      std::memcpy(sSaid, sSnap.collected, sizeof(sSaid));
      std::printf("[side-bars] counters: pieces %d/%d, sprites %d/%d, badges %d/%d, tattles %d/%d, recipes %d/%d\n",
                  sSaid[0][0], sSaid[0][1], sSaid[1][0], sSaid[1][1], sSaid[2][0], sSaid[2][1], sSaid[3][0], sSaid[3][1],
                  sSaid[4][0], sSaid[4][1]);
      std::fflush(stdout);
    }
  }
  if (*sOn != 0) {
    partyRows(dl, std::floor(leftX), std::floor(top), std::floor(leftW), leftEnd);
    placeCard(dl, std::floor(rightX), std::floor(top), std::floor(rightW), rightEnd, u);
  }
  ImGui::End();
}

const bool sAdded = [] {
  sOn = portSettingsDeclare("side_bar_info", 1, 0, 1);
  portSettingsAddToggle("Display", "Side bar info",
                        "Where the picture has bars beside it, they show the party's HP and FP, the area's map and "
                        "the Trouble taken instead of black. Never under the touch controls.",
                        0, "side_bar_info", "side bars pillarbox 4:3 hp fp map trouble info edges black");
  sCounters = portSettingsDeclare("side_bar_counters", 3, 0, 3);
  static const char* const kCount[] = {"Off", "This room", "This area", "Whole game"};
  portSettingsAddChoice("Display", "Side bar counters",
                        "Where the picture has bars beside it, they count the Star Pieces and Shine Sprites found. Whole "
                        "game counts badges, Tattles and recipes too.",
                        0, "side_bar_counters", kCount, 4,
                        "side bars pillarbox 4:3 star piece shine sprite badge tattle recipe counter collectible hud");
  portSettingsAddOverlay(overlay, nullptr);
  return true;
}();

} // namespace
