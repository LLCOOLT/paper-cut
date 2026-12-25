/* Place names (GitHub #84; the Remake tab's "Scenes and text" group, the Experimental "place_names"):
 *
 *  - "area_banner_every" (Off, Banner, Small sign): a place's name on every entry into an area, not only the
 *    first time a few areas show it, once Mario is free in the new area's first room. Banner: the game's area
 *    name banner (evt_telop.c's, the remake's place scroll when its UI look is on), for about three seconds.
 *    Small sign: a little sign at the edge (the remake's, with its menus' look; else Paper Cut's own small
 *    window), also up while the status bar is out by the button or by standing still. Never picked: Small sign
 *    with the remake's menus, Off without. Every area has one: the game's own name where its text has one
 *    (menu_monosiri_<area>), else Paper Cut's. port/src/aurora/place_names_aurora.c.
 *  - "area_banner_more" (on by default; Display > HUD and pop-ups, "More place banners"): the places the game
 *    gives no banner of its own (the Rogueport Sewers, Shhwonk Fortress, Flurrie's House, Twilight Trail, the
 *    Excess Express, Poshley Sanctum, Bowser's Castle, the Pit of 100 Trials) get theirs the first time Mario walks
 *    in, as the game does for the rest: once a file, while the story is still at that first visit; Paper Cut's own
 *    rooms (the trophy and screening rooms) on every arrival. With "area_banner_every" these places count as
 *    places of their own too. port/src/aurora/place_names_aurora.c.
 *  - "remake_place_names" (on by default): the remake's names for places the GameCube game names otherwise.
 *    Today one: the Rogueport Sewers are "Rogueport Underground", in the banner, the area map, fast travel's
 *    map, the Journal and Paper Cut's own text (Discord, Archipelago, Player Troubles). The game's own
 *    dialogue keeps its words.
 */
#ifndef PORT_PLACE_NAMES_H
#define PORT_PLACE_NAMES_H

#ifdef __cplusplus
extern "C" {
#endif

/* "area_banner_every" */
#define PORT_PLACE_ENTRY_AUTO (-1) /* never picked: the sign with the remake's menus, else off */
#define PORT_PLACE_ENTRY_OFF 0
#define PORT_PLACE_ENTRY_BANNER 1
#define PORT_PLACE_ENTRY_SIGN 2
/* what the file says (AUTO when never picked) */
int portAreaBannerChoice(void);
/* the settings now (0 off) */
int portAreaBannerEvery(void);
int portAreaBannerMore(void);
int portRemakePlaceNames(void);
/* "remake_place_names" (Remake rules > Scenes and text > Remake place names): the places the player's own linked
 * remake renamed go by its names, in the language of the game's own text (the Rogueport Sewers are the Rogueport Underground), read
 * from the remake's text when asked; none of it is kept in Paper Cut. Which areas are renamed is found by comparing
 * the remake's English names with the game's. Without the setting, or without the remake linked, the game's own
 * names stay. portPlaceNameMsg gives every text that reads a place's name (menu_monosiri_<area>: the Journal's map,
 * the Tattle Log, the album, the hints...) its new name; the rest go by these. */
/* A place's English name as Paper Cut shows it: the remake's name (UTF-8, in the menu's language) for one it renames,
 * else english itself. Translate the result with portTr only when it is english. */
const char* portPlaceNameEnglish(const char* english);
/* For an area code ("tik"): the remake's name (UTF-8, in the language of the game's own text, beside whose names it
 * stands) when it renames that area, else NULL (use the area's usual name). Not to be translated. */
const char* portPlaceNameRemakeArea(const char* area);
/* The English name of one of Paper Cut's own rooms ("tik_hv": Star Haven), by map, or NULL: they stand on borrowed
 * maps, so their area's name is wrong. Translate with portTr / portTrGame. */
const char* portPlaceNameOwnRoom(const char* map);
/* The same in the game's encoding (what the game's windows and portTrGame's results are), NULL when not renamed */
const char* portPlaceNameRemakeGame(const char* area);
/* The same where Paper Cut names the places itself (the banners, the exit signs; portPlaceGameName): in the text's
 * language, or the menu's while the text is English */
const char* portPlaceNameRemakeShown(const char* area);
/* A place's name for a game text: english through portTrGame, or the remake's name in the game's encoding */
const char* portPlaceNameGame(const char* english);
/* msgSearch's hook: the game's text tag "menu_monosiri_<area>" of a renamed area, its new name in the game's encoding;
 * NULL for any other tag */
const char* portPlaceNameMsg(const char* tag);

/* The place a room is, where it is one of its own inside an area (the game's Journal names it: Shhwonk Fortress in
 * Petal Meadows, Flurrie's House in Boggly Woods, Poshley Sanctum in Poshley Heights, Bowser's Castle): its code
 * ("stn", "hou", "sin", "kpa"; menu_monosiri_<code> where the game has one), with its English name in *english when
 * that is not NULL; NULL for a room that is just its area. port/src/common/place_names_pc.c. */
const char* portPlaceRoomPlace(const char* map, const char** english);
/* A place's name to show in Paper Cut's own text (a banner, an exit's sign), in the game's encoding: the game's own
 * name (menu_monosiri_<code>) where its text has one in another language than English (a European or Japanese
 * disc's, a translation's, the remake's); with the game's text in English, Paper Cut's translation of english in the
 * menu language (the official names: the European and Japanese releases', the remake's for Dutch, Chinese and
 * Korean; Russian, Polish and Brazilian Portuguese keep the English), else english itself. NULL with neither. */
const char* portPlaceGameName(const char* code, const char* english);

/* port/src/aurora/place_names_aurora.c: the banner's frame hook (Aurora's init list, modes_aurora.c) */
void portAreaBannerInit(void);

/* src/event/evt_telop.c (PC): the game's banner shown with text (the game's encoding, kept by the caller
 * until it is down), for about three seconds; and whether a banner (the game's own or this) is up now. */
void portTelopShow(const char* gameText);
int portTelopUp(void);
/* its step, once a game frame (the banner's hook calls it) */
void portTelopFrame(void);

#ifdef __cplusplus
}
#endif

#endif
