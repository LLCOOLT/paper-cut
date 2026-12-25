// The sway of the sunken view (port/include/port/remake_sea_math.h): the room's side (remake_3d_deferred.inc) hands
// it over each frame it is wanted; port/settings/features/room_eventfilter.cpp draws it after the tone map. A frame that
// hands nothing over has none, so it ends with the room.
#pragma once

#include "port/remake_sea_math.h"

struct RoomSway {
  rsea::Sway s;
  float viewToRoom[3][4]{}; // rows: a view point into the remake room's units
  double seconds = 0.0;     // its clock (it stands while the game is paused)
};
// (game thread, before the frame's light is composed)
void roomSwayFrame(const RoomSway& in);
