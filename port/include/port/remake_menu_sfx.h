/* Remake sound effects: the menus' own sounds, where the GameCube's menus share a few between them. Every place is one
 * call: with the remake's sounds on and that sound in the player's own copy, it plays; else the game's at that place,
 * exactly as before. All are the remake's names as keys (port/remake_names.h). TTYD_REMAKE_UI_SFX=0: the game's. */
#ifndef PORT_REMAKE_MENU_SFX_H
#define PORT_REMAKE_MENU_SFX_H

#ifndef TARGET_PC
/* (the GameCube's: the game's sound alone) */
#define WIN_SFX(sfx, key) psndSFXOn(sfx)
#define WIN_SFX_STEP(sfx, now, key, end) psndSFXOn(sfx)
#define WIN_SFX_ONLY(key) ((void)0)
#define WIN_SFX_NAMED(name, key) psndSFXOn(name)
#define WIN_SFX_FROM(now, w) ((void)0)
#else
#ifndef __cplusplus
#include "sfx_name_word.h" /* (the game's: its C alone) */
#endif
#include "port/remake_sfx.h"

/* the common ones: a big cursor, chosen, no */
#define RMS_CURSOR               "#h5a8d616e992e1f16"
#define RMS_CHOSEN               "#h89b69586c1d47734"
#define RMS_NO                   "#h9fc7178af1d98c7b"
/* a list's cursor, and where it can't go */
#define RMS_LIST                 "#h5f3941e6acb34088"
#define RMS_LIST_END             "#h21cb7d32136ac612"
/* the help box: a page back or on, come to rest at the first, the last, one between; a long text comes and goes */
#define RMS_HELP_UP              "#hb99a5f4c9403bfcc"
#define RMS_HELP_DOWN            "#h4c15710dcd6c0e39"
#define RMS_HELP_FIRST           "#hf93c49a1b71af657"
#define RMS_HELP_LAST            "#h05e3ff0d4feabb4a"
#define RMS_HELP_REST_UP         "#hf93c4ea1b71afed6"
#define RMS_HELP_REST_DOWN       "#h05e4020d4feac063"
#define RMS_HELP_ON              "#hb950754c93c5acb4"
#define RMS_HELP_OFF             "#ha949331f18cdfc4e"
/* the sort window */
#define RMS_SORT_IN              "#he6398a5e194e4a06"
#define RMS_SORT_OUT             "#h70324be4f5c22e67"
/* the Items tab: onto the Important Things, onto the items, into either list, back out; an item picked, on whom, back */
#define RMS_ITEM_TO_KEYS         "#hddfe1c46da74046a"
#define RMS_ITEM_TO_ITEMS        "#he9109fdb83399e0f"
#define RMS_ITEM_IN              "#h5197c7d3d02227a4"
#define RMS_KEYS_IN              "#hbd73a95b575ada91"
#define RMS_ITEM_OUT             "#h07e690901f42ec55"
#define RMS_ITEM_PICK            "#h8f60779fff86718c"
#define RMS_ITEM_USE             "#he58972f28021d0e0"
#define RMS_ITEM_BACK            "#h4b5d33da7c48e72e"
/* the letters: opened, along them, closed; the text moving (a loop) */
#define RMS_MAIL_OPEN            "#h28ecc7096fd27c2c"
#define RMS_MAIL_LIST            "#h7f617326738431ce"
#define RMS_MAIL_CLOSE           "#h30b3611cd2e8d2ce"
#define RMS_MAIL_TEXT            "#h0581b3fd04701ca2"
/* the Party tab: the ring turned, into the moves and out */
#define RMS_PARTY_TURN           "#h70d418d12b7bdd93"
#define RMS_PARTY_IN             "#h00ccc1bb8440083f"
#define RMS_PARTY_OUT            "#hcee16ca1d55929e4"
/* Mario's Star Powers: the list opened and shut */
#define RMS_POWERS_IN            "#h723059b0d4c70e2d"
#define RMS_POWERS_OUT           "#h898dd5595763b58f"
/* a badge put on, taken off */
#define RMS_BADGE_ON             "#h83f1230452e89839"
#define RMS_BADGE_OFF            "#h1b71cf58e15195f5"
/* the Journal: a page in, out; the Crystal Stars turned, one chosen, an empty place chosen */
#define RMS_PAGE_IN              "#h7478ed60670a6de8"
#define RMS_PAGE_OUT             "#h02684ecf1e21a90d"
#define RMS_STARS_TURN           "#h177c3937953ecc3a"
#define RMS_STAR                 "#hb09a3c7c50da10be"
#define RMS_STAR_NONE            "#h76676c4b1cd32100"
/* its Tattle Log: along it, where it can't go, another page; its map: another place */
#define RMS_TATTLE               "#h0ccae6f6d80d86a8"
#define RMS_TATTLE_END           "#h72a43190629dcb72"
#define RMS_TATTLE_PAGE          "#hbcb61e3b15ba37d1"
#define RMS_MAP_PLACE            "#hb2b18cdbb7bc3ec7"
/* the name entry: along the letters, one typed, the end, the last rubbed out, another page of letters, a step back, nothing to go back to, off the letters; opened, closed */
#define RMS_NAME_MOVE            "#hc1cd6274bdf094c8"
#define RMS_NAME_TYPE            "#h9aed580474a092d5"
#define RMS_NAME_END             "#h9aed550474a08dbc"
#define RMS_NAME_DELETE          "#hd34eaaaa3b5cab45"
#define RMS_NAME_PAGE            "#hdd618a09ca5114e2"
#define RMS_NAME_BACK            "#ha624e1eabde16b09"
#define RMS_NAME_BACK_NONE       "#h059ae1af3a23c0d0"
#define RMS_NAME_LEAVE           "#h2274c39d3329fb48"
#define RMS_NAME_OPEN            "#h89e19d718fb04b37"
#define RMS_NAME_CLOSE           "#h4ce5e424251d5d11"
/* the file select: in, along it, chosen, started, back, no, a file deleted; copied: where to, done, back, no */
#define RMS_FILE_IN              "#hfaa453628d6c7d99"
#define RMS_FILE_MOVE            "#ha6c71c1aca004f44"
#define RMS_FILE_CHOSEN          "#hc9aab2637048fa92"
#define RMS_FILE_START           "#hfee7e17d9c6b2a9d"
#define RMS_FILE_BACK            "#h0958dcafcba4cf65"
#define RMS_FILE_NO              "#hfa8d3a628d59743d"
#define RMS_FILE_DELETE          "#hba756639ca8213f1"
#define RMS_COPY_TO              "#ha86405500bf449e8"
#define RMS_COPY_DONE            "#h111d1a09ed4ab947"
#define RMS_COPY_BACK            "#h5493811f301ee8f2"
#define RMS_COPY_NO              "#h9c8cbcdd6872a2df"
/* a shop's card: in, out, from one ware to another */
#define RMS_SHOP_IN              "#ha6f1f564b305dd39"
#define RMS_SHOP_OUT             "#h7d4b531c140d0a3a"
#define RMS_SHOP_NEXT            "#h5633bcb87c10f2e4"
/* the Glitz Pit's board */
#define RMS_BOARD_IN             "#h2291334832bd63f9"
#define RMS_BOARD_OUT            "#h49df54b6646d5d73"
#define RMS_BOARD_MOVE           "#hd6d72adfe9a5af3e"
#define RMS_BOARD_CHOSEN         "#h4d02b641f95a8bdc"
/* fights: a target pointed at, chosen, back; a superguard missed */
#define RMS_TARGET               "#ha46bb03840d042d4"
#define RMS_TARGET_CHOSEN        "#h8226eb3d1e93a351"
#define RMS_TARGET_BACK          "#h4987d6168b69a3e8"
#define RMS_GUARD_MISS           "#hc4f9f95ad0d8e76c"
/* the art page: nearer, farther, the next, the one before, out; the Jukebox: along the list, one played, stopped */
#define RMS_ART_NEAR             "#h90da80d823d47a98"
#define RMS_ART_FAR              "#h0a153344ecb48fdd"
#define RMS_ART_NEXT             "#h5a1e9ad9f9c52375"
#define RMS_ART_PREV             "#h5a1e8cd9f9c50bab"
#define RMS_ART_OUT              "#he1aba7f1b95be4b4"
#define RMS_JUKE_MOVE            "#h8685d4ec356c53f7"
#define RMS_JUKE_PLAY            "#h3e909face9aacf89"
#define RMS_JUKE_STOP            "#h94468371ac9e64f0"
/* Shine Sprites and Star Pieces counted off as they are paid */
#define RMS_PAY_SHINE            "#hf8ea73a8c461478a"
#define RMS_PAY_PIECE            "#hcdbedbee1a17bd4d"

/* the place's call: sfx the game's sound as the game's code writes it */
#define WIN_SFX(sfx, key) portRemakeUiSfx(key, (int)SFX_NAME_ID(sfx))
/* over a sound of the game's called by its name */
#define WIN_SFX_NAMED(name, key) portMenuSfxNamed(name, key)
/* a sound where the game is silent */
#define WIN_SFX_ONLY(key) portRemakeUiSfx(key, 0)
/* a step in a list: where the cursor is before the frame's buttons are read (after the pointer's), then at each step
 * where it is now: moved, key; not, end, and only on a fresh press (a held direction doesn't repeat it) */
#define WIN_SFX_FROM(now, w) portMenuSfxFrom(now, ((w)->dirTrg | (w)->buttonTrg) != 0)
#define WIN_SFX_STEP(sfx, now, key, end) portMenuSfxStep((int)SFX_NAME_ID(sfx), now, key, end)
#ifdef __cplusplus
extern "C" {
#endif
void portMenuSfxFrom(int now, int fresh);
void portMenuSfxStep(int gcSound, int now, const char* key, const char* end);
/* the next portWinMouse's sound */
void portMenuSfxMouse(const char* key);
void portMenuSfxMousePlay(const char* sfx, const char* key); /* (portWinMouse's own: sfx, or key's) */
const char* portMenuSfxMouseTake(void);
/* another tab of the Start menu (its id: 0 Mario, 1 Party, 2 Items, 3 Badges, 4 Journal, Paper Cut's own) */
void portMenuSfxTab(int id);
/* a list sorted (the sort window's kind, 0-7), over the game's OK */
void portMenuSfxSorted(int kind);
/* a partner chosen in the Party tab (1-7 as the game numbers them, else another game's); gcSound the game's there */
void portMenuSfxPartner(int id, int gcSound);
/* the Crystal Star of chapter 1-7 chosen */
void portMenuSfxStar(int chapter);
/* the help box turned a page by the player; and each frame: its text, its lines, the line at its top */
void portMenuSfxHelpTurn(int down);
void portMenuSfxHelp(const void* text, int lines, int line);
/* a sound that goes on while on (the letters' text moving) */
void portMenuSfxHold(const char* key, int on);
/* the bar's Star Power as shown (hundredths) counted from was to now: a lamp lit or out */
void portMenuSfxPower(int was, int now);
/* over a sound of the game's called by its name */
void portMenuSfxNamed(const char* gcName, const char* key);
/* Shine Sprites (else Star Pieces) counted off in their window from was to now: 1 when the sound is the remake's, once
 * with each count, and the game's tick isn't played */
int portMenuSfxPaid(int shine, int was, int now);
#ifdef __cplusplus
}
#endif
#endif
#endif
