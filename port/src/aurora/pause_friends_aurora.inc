/* The Multiplayer page's friends (port/include/port/friends.h): "Play with <friend>" on its front, Friends..., a friend, a
 * player of the room, the invite's QR code. Included by pause_online_aurora.c. A page here never scrolls: what doesn't fit
 * is on its next page, turned by its last row (More). */

static uint32_t sPalId;            /* SUB_PAL: which friend */
static int sPersonAt;              /* SUB_PERSON: which player ... */
static unsigned long long sPersonIs; /* ... and that it's still the same one (a number is taken again by another game) */
static int sLetterPal;             /* SUB_LETTER was opened from a friend's page (SUB_PAL) */
static int sPageNow, sPages = 1, sPageEach = 5; /* the page shown of a list in pages, and its rows but More */
static Row sAllRows[MAX_ROWS];     /* that list whole */
static int sAllCount;
static char sPalLabels[PORT_PALS_SHOWN][64];
static char sMadeLabel[2][128];

static int palsOn(void) {
    return portFriendsOn();
}

static unsigned long long personIs(int p) {
    return (unsigned long long)ssNetSessionOf(p) ^ ((unsigned long long)ssPlayerEpoch(p) << 48);
}

static void goSub(int sub, int kind, int arg) {
    sSub = sub;
    sRow = sTop = 0;
    sWasKind = kind;
    sWasArg = arg;
}

/* a friend's name in the game's text; streamer mode: a number */
static void palName(const PortPal* pal, char* out, size_t size) {
    PortPal at;
    int i;
    if (!portStreamerMode()) {
        portTextForGame(pal->name[0] != '\0' ? pal->name : "?", out, size);
        return;
    }
    for (i = 0; portPalAt(i, &at) && at.id != pal->id; i++) {
    }
    snprintf(out, size, portTrGame("Friend %d"), i + 1);
}

static void personName(int p, char* out, size_t size) {
    portStateSyncPlayerNameShown(p, out, size);
    if (out[0] == '\0') {
        snprintf(out, size, "%s", portTrGame(p == 1 ? "The host" : "A player"));
    }
}

/* the friend the front page's first row plays with: the one played with last */
static int palFirst(PortPal* pal) {
    int i;
    for (i = 0; portPalAt(i, pal); i++) {
        if (pal->friendly) {
            return 1;
        }
    }
    return 0;
}

static void buildPalFront(void) {
    PortPal pal;
    char name[96];
    const int play = palsOn() ? portPalPlayState(&pal, NULL) : PORT_PLAY_IDLE;
    int p;
    if (!palsOn()) {
        return;
    }
    if (roomBack() && play != PORT_PLAY_IDLE) {
        return; /* (Start a new room and Back, above, are the ways on) */
    }
    if (play == PORT_PLAY_NOBODY && portPalPlayHeld()) {
        add(ROW_NEW_ROOM, "Start a new room", "Opens a room with a new code to give your friends.", 0);
    }
    if (play == PORT_PLAY_NOBODY || play == PORT_PLAY_WAIT) {
        add(ROW_PAL_OPEN, "Open the room", "You host, on your adventure: they come in the same way, with no code.", 0);
        if (play == PORT_PLAY_NOBODY) {
            add(ROW_PAL_WAIT, "Wait for them", "It asks again every 20 seconds until they're there.", 0);
        }
    }
    if (play == PORT_PLAY_STRANGER) {
        add(ROW_PAL_WAIT, "Try again", "Asks once more for your friend.", 0);
    }
    if (play != PORT_PLAY_IDLE) {
        add(ROW_PAL_STOP, "Stop", "Back to your own game.", 0);
        return;
    }
    if (!inRoom() && portOnlineMenuHasRelay() && palFirst(&pal)) {
        palName(&pal, name, sizeof(name));
        snprintf(sMadeLabel[0], sizeof(sMadeLabel[0]), portTrGame("Play with %s"), name);
        addArg(ROW_PAL_PLAY, sMadeLabel[0], "Your own room together, with no code.", 0,
               (int)pal.id);
    }
    for (p = 1; inRoom() && portDirectStrangers() == 0 && p <= SS_PLAYERS; p++) {
        if (portFriendsAddState(p) == PORT_ADD_THEY) {
            personName(p, name, sizeof(name));
            snprintf(sMadeLabel[1], sizeof(sMadeLabel[1]), portTrGame("%s wants to be friends"), name);
            addArg(ROW_PAL_ASKS, sMadeLabel[1], "{A} opens their page: Add as friend is the yes.", 0, p);
            break;
        }
    }
}

static void buildPals(void) {
    PortPal pal;
    int i;
    for (i = 0; i < PORT_PALS_SHOWN && portPalAt(i, &pal); i++) {
        palName(&pal, sPalLabels[i], sizeof(sPalLabels[i]));
        addArg(ROW_PAL, sPalLabels[i],
               pal.friendly ? "Play together, mute them, or remove them."
                            : "Not finished: the line dropped as you became friends. It's done by itself when you next "
                              "play together.",
               0, (int)pal.id);
    }
    if (i == 0) {
        if (inRoom()) {
            add(ROW_PLAYERS, "Players...", "Choose someone in the room, then Add as friend.", 0);
        } else if (portOnlineMenuHasRelay()) {
            add(ROW_HOST, "Host a room", "A room with a code for your friends: up to four play.", 0);
            add(ROW_JOIN_CODE, "Join by code...", "Type the room code your friend gives you.", 0);
        }
    }
    if (portFriendsCount() > 0) {
        add(ROW_OLD_PAGE, "Played before...", "People you've played with online: their room again, or a letter.", 0);
    }
}

/* the letters' list has them too: its place, -1 not */
static int palLetterAt(uint32_t id) {
    char mine[16], theirs[16];
    int i;
    if (!portPalMail(id, mine, sizeof(mine))) {
        return -1;
    }
    for (i = 0; i < portFriendsCount(); i++) {
        if (portFriendsMail(i, theirs, sizeof(theirs)) && strcmp(mine, theirs) == 0) {
            return i;
        }
    }
    return -1;
}

static void buildPal(void) {
    PortPal pal;
    if (!portPalGet(sPalId, &pal)) {
        return;
    }
    if (pal.friendly) {
        addArg(ROW_PAL_PLAY, "Play together", "Your own room together, with no code.",
               0, (int)pal.id);
    }
    add(ROW_PAL_MUTE, "Mute", "Their emotes, arrows, calls and letters don't reach you. They aren't told.", 0);
    if (portOnlineMenuHasRelay() && palLetterAt(pal.id) >= 0) {
        add(ROW_FRIEND_LETTER, "Write a letter...", "A set phrase they read at the Mailbox SP. It waits for them a week.", 0);
    }
    add(ROW_PAL_REMOVE, "Remove friend",
        "They can't call you, write to you or open your room together any more. They aren't told.", 1);
}

static const char* addNote(int state) {
    switch (state) {
        case PORT_ADD_THEY:
            return "They asked you: {A} says yes.";
        case PORT_ADD_ASKED:
            /* (a guest in this adventure isn't asked while its host's menu holds the world: portStateSyncFieldCalm) */
            return portStateSyncCoopHost() ? "Asked: they see it once your menu is closed. It's done once they say yes too."
                                           : "Asked. It's done once they say yes too.";
        case PORT_ADD_FRIENDS:
            return "You're friends: play together from Friends, with no code.";
        case PORT_ADD_OLD:
            return "They need Paper Cut 0.7.1 to be friends.";
        case PORT_ADD_GUESTS:
            return "Friends are made between a host and a guest: do it when one of you hosts.";
        case PORT_ADD_ADDRESS:
            return "Not on this connection: play in a room with a code.";
        default:
            return "Then you play together with no code. They're asked too, and only your two devices know.";
    }
}

static void buildPerson(void) {
    const int p = sPersonAt, host = ssNetIsHost();
    const char* why = NULL;
    int state;
    if (!playerShown(p) || p == portStateSyncMe() || personIs(p) != sPersonIs) {
        return; /* (gone, or another player has that number now) */
    }
    state = portFriendsAddState(p);
    if (state != PORT_ADD_NONE) {
        add(ROW_P_ADD, "Add as friend", addNote(state), 0);
    }
    add(ROW_P_MUTE, "Mute", "Their emotes, arrows, calls and letters don't reach you. They aren't told.", 0);
    if (portCallCan(PORT_CALL_COME, p, &why) || why != NULL) {
        add(ROW_P_COME, "Come to me", why != NULL ? why : "They're asked, and land beside you when they say yes.", 0);
    }
    why = NULL;
    if (portCallCan(PORT_CALL_GO_TO, p, &why) || why != NULL) {
        add(ROW_P_GO, "Go to them", why != NULL ? why : "You land beside them: good when you're stuck.", 0);
    }
    if (host && p >= 2) {
        add(ROW_P_REMOVE, "Remove", "They go back to their own adventure, and can't come back in this time.", 1);
        add(ROW_P_CLOSE, "Remove and close",
            "Removed, and the room is closed to new players: only those who were in it can come back.", 1);
    }
}

static void buildSame(void) {
    if (!playerShown(sPersonAt) || personIs(sPersonAt) != sPersonIs) {
        return;
    }
    add(ROW_SAME_YES, "Yes, the same person", "The one on your list is replaced by this one.", 0);
    add(ROW_SAME_NO, "No, someone else", "Both are on your list.", 0);
}

/* Players' own rows under the people */
static void buildPlayersMore(void) {
    const char* why = NULL;
    if (portCallCan(PORT_CALL_EVERYONE, 0, &why) || why != NULL) {
        add(ROW_CALL_ALL, "Call everyone", why != NULL ? why : "Everyone is asked to come to you.", 0);
    }
    if (palsOn() && ssNetIsHost() && ssNetRoom()) {
        add(ROW_DOOR, "New players",
            "Kept out: only those who have been in this room can come in. Those who are here stay.", 0);
    }
}

/* a list longer than the page: shown in pages, the last row turning them (never scrolled) */
static void buildPages(void) {
    static int sSubWas = -1;
    const int fit = sVisible > 1 ? sVisible : 2, each = fit - 1;
    int i, n;
    if (sSubWas != sSub) {
        sSubWas = sSub;
        sPageNow = 0;
    }
    sPages = 1;
    sPageEach = each;
    sAllCount = sCount;
    memcpy(sAllRows, sRows, sizeof(sRows[0]) * (size_t)sCount);
    if (sCount <= fit) {
        sPageNow = 0;
        return;
    }
    sPages = (sCount + each - 1) / each;
    if (sWasKind >= 0 && sWasKind != ROW_PAGES) { /* (the page the cursor's row is on) */
        for (i = 0; i < sCount; i++) {
            if (sRows[i].kind == sWasKind && (sWasArg < 0 || sRows[i].arg == sWasArg)) {
                sPageNow = i / each;
                break;
            }
        }
    }
    sPageNow = sPageNow >= sPages ? sPages - 1 : sPageNow;
    n = sCount - sPageNow * each;
    n = n > each ? each : n;
    memmove(&sRows[0], &sRows[sPageNow * each], sizeof(sRows[0]) * (size_t)n);
    sCount = n;
    add(ROW_PAGES, "More", "Left and right (or {A}) turn the page.", 0);
}

/* the next page's first row, or the last one of the page before */
static void pageTurn(int dir) {
    int at;
    sPageNow = (sPageNow + (dir < 0 ? sPages - 1 : 1)) % sPages;
    at = dir > 0 ? sPageNow * sPageEach : (sPageNow + 1) * sPageEach - 1;
    at = at >= sAllCount ? sAllCount - 1 : at;
    while (at > 0 && !selectable(sAllRows[at].kind)) {
        at--;
    }
    sWasKind = sAllRows[at].kind;
    sWasArg = sAllRows[at].arg;
    sRow = at - sPageNow * sPageEach;
    build();
}

static int inPages(int sub) {
    return portOnl(PORT_ONL_PAGES) ? 1 : palsOn() && (sub == SUB_PALS || sub == SUB_PAL || sub == SUB_PERSON || sub == SUB_SAME || sub == SUB_PLAYERS ||
                        sub == SUB_FRIENDS || sub == SUB_FRIEND);
}

/* --- what a row says at its right --- */

static long dayOf(time_t t) {
    struct tm at;
    const struct tm* l = localtime(&t);
    if (l == NULL) {
        return 0;
    }
    at = *l;
    at.tm_hour = 12;
    at.tm_min = at.tm_sec = 0;
    return (long)(mktime(&at) / 86400);
}

static void lastText(const PortPal* pal, char* out, size_t size) {
    const long days = pal->last > 0 ? dayOf(time(NULL)) - dayOf((time_t)pal->last) : -1;
    if (pal->player != 0) {
        snprintf(out, size, "%s", portTrGame("Here now"));
    } else if (!pal->friendly) {
        snprintf(out, size, "%s", portTrGame("Not finished"));
    } else if (days == 0) {
        snprintf(out, size, "%s", portTrGame("Played today"));
    } else if (days == 1) {
        snprintf(out, size, "%s", portTrGame("Played yesterday"));
    } else if (days > 1 && days < 100) {
        snprintf(out, size, portTrGame("Played %d days ago"), (int)days);
    }
}

static void palValue(const Row* r, char* out, size_t size) {
    PortPal pal;
    switch (r->kind) {
        case ROW_PAL:
            if (portPalGet((uint32_t)r->arg, &pal)) {
                lastText(&pal, out, size);
            }
            break;
        case ROW_PAL_MUTE:
            if (portPalGet(sPalId, &pal)) {
                snprintf(out, size, "%s", portTrGame(pal.muted ? "On" : "Off"));
            }
            break;
        case ROW_P_MUTE:
            snprintf(out, size, "%s", portTrGame(portFriendsMuted(sPersonAt) ? "On" : "Off"));
            break;
        case ROW_P_ADD: {
            const int s = portFriendsAddState(sPersonAt);
            const char* said = s == PORT_ADD_ASKED ? "Asked" : s == PORT_ADD_THEY ? "Asked you" : s == PORT_ADD_FRIENDS ? "Friends" : NULL;
            if (said != NULL) {
                snprintf(out, size, "%s", portTrGame(said));
            }
            break;
        }
        case ROW_DOOR:
            snprintf(out, size, "%s", portTrGame(portFriendsDoorShut() ? "Kept out" : "Let in"));
            break;
        case ROW_PAGES:
            snprintf(out, size, "%d/%d", sPageNow + 1, sPages);
            break;
#ifndef __EMSCRIPTEN__
        case ROW_GROUP:
            if (r->arg == SUB_WAYS && portLabOn("lan_find") && portLanFindCount() > 0) {
                snprintf(out, size, portTrGame("%d found"), portLanFindCount());
            }
            break;
#endif
        default:
            break;
    }
}

/* a row this player can't use now: grey, its note says why */
static int palOff(const Row* r) {
    const char* why = NULL;
    switch (r->kind) {
        case ROW_P_ADD: {
            const int s = portFriendsAddState(sPersonAt);
            return s == PORT_ADD_OLD || s == PORT_ADD_GUESTS || s == PORT_ADD_ADDRESS;
        }
        case ROW_P_COME:
            return !portCallCan(PORT_CALL_COME, sPersonAt, &why);
        case ROW_P_GO:
            return !portCallCan(PORT_CALL_GO_TO, sPersonAt, &why);
        case ROW_CALL_ALL:
            return !portCallCan(PORT_CALL_EVERYONE, 0, &why);
        case ROW_PAL_PLAY:
            return inRoom();
        default:
            return 0;
    }
}

/* --- A, left and right --- */

static const char* addPerson(uint32_t replaces) {
    const char* why = NULL;
    const int they = portFriendsAddState(sPersonAt) == PORT_ADD_THEY;
    if (!portFriendsAdd(sPersonAt, replaces, &why)) {
        return why;
    }
    return they ? "You said yes." : "Asked: it's done once they say yes too.";
}

static const char* palAct(const Row* r, int dir) {
    const char* why = NULL;
    switch (r->kind) {
        case ROW_PAL_PLAY:
            if (dir == 0) {
                if (!portPalPlay((uint32_t)r->arg, &why)) {
                    return why;
                }
                goSub(SUB_MAIN, -1, -1);
            }
            return NULL;
        case ROW_PAL_OPEN:
            if (dir == 0) {
                portPalPlayOpen();
            }
            return NULL;
        case ROW_PAL_WAIT:
            if (dir == 0) {
                portPalPlayWait();
            }
            return NULL;
        case ROW_PAL_STOP:
            if (dir == 0) {
                portPalPlayStop();
            }
            return NULL;
        case ROW_PAL_ASKS:
            if (dir == 0) {
                sPersonAt = r->arg;
                sPersonIs = personIs(r->arg);
                goSub(SUB_PERSON, ROW_P_ADD, -1);
            }
            return NULL;
        case ROW_PAL:
            if (dir == 0) {
                sPalId = (uint32_t)r->arg;
                goSub(SUB_PAL, -1, -1);
            }
            return NULL;
        case ROW_OLD_PAGE:
            if (dir == 0) {
                goSub(SUB_FRIENDS, -1, -1);
            }
            return NULL;
        case ROW_PAL_MUTE: {
            PortPal pal;
            if (portPalGet(sPalId, &pal)) {
                portPalMute(sPalId, !pal.muted);
            }
            return NULL;
        }
        case ROW_PAL_REMOVE:
            if (dir == 0) {
                portPalRemove(sPalId);
                goSub(SUB_PALS, -1, -1);
                return "Removed.";
            }
            return NULL;
        case ROW_P_ADD:
            if (dir != 0) {
                return NULL;
            }
            switch (portFriendsAddState(sPersonAt)) {
                case PORT_ADD_CAN:
                case PORT_ADD_THEY:
                    if (portFriendsSameName(sPersonAt) != 0) {
                        goSub(SUB_SAME, -1, -1);
                        return NULL;
                    }
                    return addPerson(0);
                default:
                    return addNote(portFriendsAddState(sPersonAt));
            }
        case ROW_SAME_YES:
        case ROW_SAME_NO:
            if (dir == 0) {
                const uint32_t same = r->kind == ROW_SAME_YES ? portFriendsSameName(sPersonAt) : 0;
                goSub(SUB_PERSON, ROW_P_ADD, -1);
                return addPerson(same);
            }
            return NULL;
        case ROW_P_MUTE:
            portFriendsMutePlayer(sPersonAt, !portFriendsMuted(sPersonAt));
            return NULL;
        case ROW_P_COME:
        case ROW_P_GO:
        case ROW_CALL_ALL:
            if (dir == 0) {
                const int kind = r->kind == ROW_P_COME ? PORT_CALL_COME : r->kind == ROW_P_GO ? PORT_CALL_GO_TO : PORT_CALL_EVERYONE;
                if (!portCallSend(kind, kind == PORT_CALL_EVERYONE ? 0 : sPersonAt, &why)) {
                    return why;
                }
                return kind == PORT_CALL_GO_TO ? "You land there once the menu is closed." : "Called.";
            }
            return NULL;
        case ROW_P_REMOVE:
        case ROW_P_CLOSE:
            if (dir == 0) {
                const int told = r->kind == ROW_P_CLOSE ? portFriendsRemoveClose(sPersonAt) : portStateSyncRemove(sPersonAt);
                goSub(SUB_PLAYERS, -1, -1);
                return told ? "Removed: they're told, and their copy of the adventure is kept."
                            : "They're not in the room any more.";
            }
            return NULL;
        case ROW_DOOR:
            portFriendsDoorSet(!portFriendsDoorShut());
            return NULL;
        case ROW_GROUP:
            if (dir == 0) {
                goSub(r->arg, -1, -1);
            }
            return NULL;
        case ROW_PAGES:
            sPageNow = (sPageNow + (dir < 0 ? sPages - 1 : 1)) % (sPages > 0 ? sPages : 1);
            return NULL;
        case ROW_QR:
            if (dir == 0) {
                sHelpPage.open = 1;
                sHelpPage.page = HELP_QR;
            }
            return NULL;
        default:
            return NULL;
    }
}

/* B on one of these pages: the one before it. 1 done */
static int palBack(void) {
    if (sSub == SUB_PAL) {
        goSub(SUB_PALS, ROW_PAL, (int)sPalId);
    } else if (sSub == SUB_PERSON) {
        goSub(SUB_PLAYERS, ROW_PLAYER, sPersonAt);
    } else if (sSub == SUB_SAME) {
        goSub(SUB_PERSON, ROW_P_ADD, -1);
    } else if (sSub == SUB_FRIENDS && palsOn()) {
        goSub(SUB_PALS, ROW_OLD_PAGE, -1);
    } else if (sSub == SUB_LETTER && sLetterPal) {
        sLetterPal = 0;
        sLetterAsked = NULL;
        goSub(SUB_PAL, ROW_FRIEND_LETTER, -1);
    } else {
        return 0;
    }
    return 1;
}

/* --- the status over the rows --- */

static void palStatus(char* title, size_t titleSize, char* detail, size_t detailSize) {
    char name[96];
    PortPal pal;
    int seconds = 0;
    const int play = palsOn() ? portPalPlayState(&pal, &seconds) : PORT_PLAY_IDLE;
    if (sSub == SUB_MAIN && play != PORT_PLAY_IDLE && !roomBack()) {
        const char* why = portPalPlayWhy();
        palName(&pal, name, sizeof(name));
        if (play == PORT_PLAY_TRYING) {
            snprintf(title, titleSize, portTrGame(ssNetIsHost() && portStateSyncOn() ? "Opening your room with %s..." : "Looking for %s..."), name);
            return;
        }
        snprintf(title, titleSize, portTrGame(play == PORT_PLAY_STRANGER ? "This isn't %s's room." : "%s isn't there yet."), name);
        if (play == PORT_PLAY_WAIT) {
            snprintf(detail, detailSize, portTrGame("Asking again in %d seconds."), seconds);
        } else if (why[0] != '\0') {
            snprintf(detail, detailSize, "%s", portOnlineNoteTr(why, 1));
        } else {
            snprintf(detail, detailSize, "%s",
                     portTrGame(play == PORT_PLAY_STRANGER ? "Someone else opened it. You weren't let into their game."
                                                           : "Open the room and they can come in, or wait for them."));
        }
        return;
    }
    if ((sSub == SUB_MAIN || sSub == SUB_INVITE) && portStateSyncPhase() == PORT_SYNC_WAITING && ssNetIsHost() &&
        !ssNetRoomBack() && portFriendsRoomPal(portStateSyncCode(), &pal)) {
        palName(&pal, name, sizeof(name));
        snprintf(title, titleSize, portTrGame("Room open: waiting for %s."), name);
        snprintf(detail, detailSize, "%s", portTrGame("They choose to play with you on their Multiplayer page: no code needed."));
        return;
    }
    if (sSub == SUB_PALS) {
        snprintf(title, titleSize, "%s", portTrGame("Friends"));
        snprintf(detail, detailSize, "%s",
                 portTrGame(portPalCount() > 0 ? "Kept on this device only."
                                               : "No friends yet. In a room: Players, choose them, then Add as friend."));
    } else if (sSub == SUB_PAL && portPalGet(sPalId, &pal)) {
        palName(&pal, name, sizeof(name));
        snprintf(title, titleSize, "%s", name);
        detail[0] = '\0';
        lastText(&pal, detail, detailSize);
    } else if (sSub == SUB_PERSON) {
        personName(sPersonAt, name, sizeof(name));
        snprintf(title, titleSize, "%s", name);
        {
            Row r;
            memset(&r, 0, sizeof(r));
            r.kind = ROW_PLAYER;
            r.arg = sPersonAt;
            detail[0] = '\0';
            valueText(&r, detail, detailSize);
        }
    } else if (sSub == SUB_SAME) {
        personName(sPersonAt, name, sizeof(name));
        snprintf(title, titleSize, "%s", portTrGame("The same person?"));
        snprintf(detail, detailSize, portTrGame("%s is on your friends list already."), name);
    } else if (sSub == SUB_FRIENDS && palsOn()) {
        snprintf(title, titleSize, "%s", portTrGame("Played before"));
        snprintf(detail, detailSize, "%s", portTrGame("Kept on this device only."));
    }
}

/* --- the invite's QR code: a phone's camera opens Paper Cut on this room --- */

static void qrDisp(WindowWork* wp, f32 x, f32 y) {
    static uint8_t sCode[qrcodegen_BUFFER_LEN_FOR_VERSION(6)], sTemp[qrcodegen_BUFFER_LEN_FOR_VERSION(6)];
    static char sOf[64];
    static int sOk;
    static char sLines[6][PORT_PAUSE_WRAP_LINE];
    const GXColor white = {0xFF, 0xFF, 0xFF, 0xFF}, black = {0x00, 0x00, 0x00, 0xFF};
    char link[64] = "";
    const f32 side = 214.0f, top = y + STATUS_TOP - 14.0f, left = x + PANEL_X + 22.0f;
    f32 textX = left + side + 18.0f, one;
    int n, i, j, k, size;
    portStateSyncInviteLink(link, sizeof(link));
    if (strcmp(link, sOf) != 0) {
        snprintf(sOf, sizeof(sOf), "%s", link);
        sOk = link[0] != '\0' && qrcodegen_encodeText(link, sTemp, sCode, qrcodegen_Ecc_MEDIUM, qrcodegen_VERSION_MIN, 6,
                                                      qrcodegen_Mask_AUTO, true);
    }
    winKirinukiGX(wp, 0, x + PANEL_X, y + STATUS_TOP, PANEL_W, side + 28.0f);
    winFontInit();
    fitText(textX, top - 4.0f, PANEL_W - side - 60.0f, 0.85f, kHeading, portTrGame("Scan to join"), 0);
    n = portPauseWrapLines(portTrGame(portStreamerMode() ? "Not shown while Streamer mode is on."
                                                         : "Your friend scans this with their phone's camera, and Paper "
                                                           "Cut opens on this room."),
                           PANEL_W - side - 60.0f, 0.65f * GROW, sLines, 6);
    for (i = 0; i < n && i < 6; i++) {
        fitText(textX, top - 34.0f - (f32)i * 20.0f * GROW, PANEL_W - side - 60.0f, 0.65f * GROW, kBlack, sLines[i], 0);
    }
    if (!sOk || portStreamerMode()) {
        return;
    }
    size = qrcodegen_getSize(sCode);
    one = side / (f32)(size + 8); /* (four empty modules around it, as a camera wants) */
    box(left, top, side, side, white);
    for (j = 0; j < size; j++) {
        for (i = 0; i < size; i = k) {
            const bool on = qrcodegen_getModule(sCode, i, j);
            for (k = i + 1; k < size && qrcodegen_getModule(sCode, k, j) == on; k++) {
            }
            if (on) {
                box(left + (f32)(i + 4) * one, top - (f32)(j + 4) * one, (f32)(k - i) * one, one + 0.05f, black);
            }
        }
    }
}
