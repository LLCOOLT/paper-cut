#pragma once
/* Merluvlee's card ritual (rels/tik tik_00.c uranai_init) measures her on screen through an offscreen box
 * (evt_offscreen_get_boundingbox), which waits until she has been drawn there. When she is not drawn (off
 * camera: Mario far from her table, a scene that starts her reading from elsewhere) the GameCube's wait never
 * ends and her reading stalls with the screen black. The port's own wait: the same box as soon as she is drawn,
 * else after PORT_URANAI_BOX_WAIT frames a box as she stands at her table, so the reading always goes on.
 * CALL(portEvtUranaiBox, STRING("ofs"), LW(0), LW(1), LW(2), LW(3)): the same outputs */
#define PORT_URANAI_BOX_WAIT 20
struct EventEntry;
int portEvtUranaiBox(struct EventEntry* event, int isFirstCall);
