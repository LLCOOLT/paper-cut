// The people who fade with what they stand on while the camera is near it (remake_nearfade.inc; port/remake_charmove.h).

// how much of the NPC of this name (the GameCube's, Shift-JIS) is seen: 1 all, 0 not drawn at all
float portRemake3dNearNpc(const char* name) { return nearNpcSeen(name); }
