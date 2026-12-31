#ifndef PORT_SUPERLUIGI_EVT_H
#define PORT_SUPERLUIGI_EVT_H

/* Script functions used by Luigi's partners' field abilities. */
typedef struct PartyEntry PartyEntry;
#include "party.h"
#include "evt/evt_cmd.h"
#include "evt/evt_bero.h"
#include "evt/evt_case.h"
#include "driver/casedrv.h"
#include "evt/evt_cam.h"
#include "evt/evt_eff.h"
#include "evt/evt_fade.h"
#include "evt/evt_item.h"
#include "evt/evt_map.h"
#include "evt/evt_mario.h"
#include "evt/evt_mobj.h"
#include "evt/evt_msg.h"
#include "evt/evt_npc.h"
#include "evt/evt_party.h"
#include "evt/evt_pouch.h"
#include "evt/evt_seq.h"
#include "evt/evt_snd.h"
#include "evt/evt_story.h"
#include "evt/evt_sub.h"
#include "driver/npcdrv.h"
#include "driver/animdrv.h"
#include "manager/evtmgr.h"
#include "manager/evtmgr_cmd.h"
#include "party/party_move.h"
#include "party/party_hit.h"
#include "pmario_sound.h"

USER_FUNC(evt_sl_ability_done);
USER_FUNC(evt_sl_point_off);
USER_FUNC(evt_sl_where);
USER_FUNC(evt_sl_prompt);
USER_FUNC(evt_sl_swim_point);
USER_FUNC(evt_sl_swim_clear);

/* A friend's run at a troublemaker in the audience: every friend's battle unit data tag 6 (luigi_partners_pc.c) */
extern EvtWord portSlFriendAudienceAttack[];
/* A friend's turn toward x = LW(0) before a trip, and his run home turned toward it (luigi_partners_pc.c); both
   CALL_CHILD, both overwrite LW(15) */
extern EvtWord portSlFriendFaceTo[];
extern EvtWord portSlFriendGoHome[];

/* The timed press of a friend's move that lands on a foe (command 1), judged as the game's own are (Goombella's Headbonk,
 * Mario's jumps): from half the window before the hit to half after it, the A shown pressed meanwhile. Judged at the
 * hit itself, a player who pressed on seeing it was always too late. Uses LW(0) */
#define LUIGI_AC_TIMED_WINDOW                                                                                 \
    CALL(btlevtcmd_ac_timing_flag_onoff, 1, 1)                                                                \
    CALL(btlevtcmd_ac_timing_get_success_frame, LW(0))                                                        \
    DIVIDE(LW(0), 2)                                                                                          \
    WAIT_FRAMES(LW(0))                                                                                        \
    CALL(btlevtcmd_ac_timing_flag_onoff, 0, 1)                                                                \
    CALL(btlevtcmd_ResultAC)

#endif
