/* The Multiplayer page in short pages (0.7.1, PORT_ONL_PAGES): the front has six rows at most, what people come for
 * first, and what belongs together is behind one of them. In a room, that room's things come first. No page scrolls: one
 * that doesn't fit (Large text, a long status, many players) turns by its last row, More (buildPages). Included by
 * pause_online_aurora.c. With the switch off the pages are as 0.7.0's. */

static int pagesOn(void) {
    return portOnl(PORT_ONL_PAGES);
}

/* the pages on the way here, each with the row that opened it: B goes back along them (port/include/port/online_pages.h) */
static PortPagePath sPath;

static void homeSync(void) {
    if (pagesOn() && portPathNow(&sPath) != sSub) {
        portPathTo(&sPath, sSub, -1, -1, -1);
    }
}

static void homeSet(int from, const Row* r) {
    portPathTo(&sPath, sSub, from, r->kind, r->arg);
}

/* a page with no rows left: the one before it */
static int homeUp(void) {
    int kind, arg;
    return portPathBack(&sPath, &kind, &arg);
}

/* the row a page has on the front (0.7.0's), for a page no row of the one before opened */
static int pageRow(int sub) {
    return sub == SUB_SEATS     ? ROW_SEATS
           : sub == SUB_INVITE  ? ROW_INVITE_PAGE
           : sub == SUB_PLAYERS ? ROW_PLAYERS
           : sub == SUB_RULES   ? ROW_RULES
           : sub == SUB_HUB     ? ROW_HUB_PAGE
           : sub == SUB_FRIENDS || sub == SUB_PALS ? ROW_FRIENDS_PAGE
           : sub == SUB_LUA     ? ROW_LUA_PAGE
           : sub == SUB_HANDOFF ? (sHandoffLeave ? ROW_LEAVE : ROW_HANDOFF_PAGE)
                                : ROW_PARTY;
}

/* B on a page inside; 1 done */
static int homeBack(void) {
    const int sub = sSub;
    int to, kind, arg;
    if (!pagesOn() || sub == SUB_MAIN) {
        return 0;
    }
    homeSync();
    to = portPathBack(&sPath, &kind, &arg);
    goSub(to, kind < 0 || sub == SUB_HANDOFF ? pageRow(sub) : kind, arg);
    sGrid.open = sub == SUB_DM || sub == SUB_RUSH; /* (the commander's and the rush's: back to the pictures) */
    sHandoffLeave = 0;
    sRemoveStep = 0;
    sMark = 0;
    sLetterAsked = NULL;
    return 1;
}

/* a page's rows behind one row (none: no row) */
static void group(int sub, void (*rows)(void), const char* label, const char* note) {
    const int at = sCount, set = sSetCount;
    rows();
    if (sCount > at) {
        sCount = at;
        sSetCount = set;
        addArg(ROW_GROUP, label, note, 0, sub);
    }
}

static void addDiag(void) {
    add(ROW_DIAG, "Copy diagnostics",
        "A short text about this connection for a report: your build, the join's steps, the last online lines "
        "(no names, no room code). Only to the clipboard: nothing is sent anywhere.",
        0);
}

/* Seats...: who plays whom, on this screen and in a room */
static void rowsTeam(void) {
    add(ROW_SEATS, "Who's who...", "Who plays Mario, the partner and the companions, and swaps between you.", 0);
    add(ROW_BROTHERS, "Brothers mode",
        "Player 2 plays Luigi: beside Mario, or in the partner's place (just Mario and Luigi). Online, the host's.",
        0);
    add(ROW_TEAM_BONUS, "Team bonus",
        "When everyone in a turn lands their action command, a little extra Star Power. Two players or more.", 0);
}

/* Party and more...: other ways to play than the adventure */
static void rowsPlay(void) {
    if (portLabOn("online_party") || !inRoom()) {
        add(ROW_PARTY, "Party...",
            portTogetherCanPick() ? "Versus, the raid boss, a boss rush, the quiz, card duels, bingo or a dungeon "
                                    "master: everyone goes straight in, no save needed."
                                  : "The host chooses what you play: you go straight in.",
            0);
    }
    if (!inRoom() && portOnlineMenuHasRelay() && portLabOn("hub")) {
        add(ROW_HUB_PAGE, "Hub lobbies...",
            "Walk Rogueport, Glitzville or the trophy room with up to 15 other players: emotes and set phrases, no "
            "battles.",
            0);
    }
    if (!inRoom() && portNotesOn()) {
        add(ROW_NOTES, "Paper notes...",
            "Leave a note where Mario stands for other players, and rate the ones they left in this room.", 0);
    }
    if (inRoom() && ssNetIsHost() && portLabOn("online_own")) {
        add(ROW_OWN_GAME, "Each in their own game",
            "Everyone plays their own adventure instead of yours together, the progress shared both ways. Off: "
            "your adventure together again.",
            0);
    }
    if (inRoom() && portStateSyncPhase() == PORT_SYNC_LINKED &&
        (portLuaPartyCount() > 0 || portLuaPartyNow(NULL, NULL) != PORT_LUA_PARTY_OFF)) {
        add(ROW_LUA_PAGE, "Mod party modes...",
            "Room modes from your Lua mods, such as tag or a coin rush. Every player needs the same mods.", 0);
    }
}

/* Options...: settings, help and a report */
static void rowsTools(void) {
    if (inRoom() && portStateSyncPhase() == PORT_SYNC_LINKED && !ssNetIsHost()) {
        add(ROW_RULES, "Rules...", "The host's rule settings that differ from yours: the room plays on the host's.", 0);
    }
    add(ROW_MP_SETTINGS, "Multiplayer settings...",
        "Second player, players, colours, the camera, Brothers mode, duo moves and more.", 0);
    add(ROW_HELP, "? How multiplayer works",
        "On one screen and online: joining, the seats, the cards, the audience, rooms and codes.", 0);
    addSetting("paper_echoes");
    addSetting("coop_pings");
    addDiag();
}

/* Online options...: each player's own, in a room and out of one */
static void rowsNet(void) {
    if (!inRoom()) {
        add(ROW_NAME, "Your name", "What the others see in the room: at first a made-up name. Up to 24 letters.", 0);
        if (portOnlineMenuHasRelay()) {
            add(ROW_LIST_MINE, "List my room",
                "Rooms you host are in the room list: anyone can join them. Off, only those with the code can.", 0);
        }
#ifndef __EMSCRIPTEN__
        if (portLabOn("lan_find")) {
            add(ROW_LAN_SHOW, "Show my room on this network",
                "Rooms you host are listed on other Paper Cut games on the same network, to join without a code. Only "
                "your local network hears it, never the internet.",
                0);
        }
#endif
    }
    if (portLabOn("streamer")) {
        add(ROW_STREAMER, "Streamer mode",
            "Room codes, addresses and other players' names are never on screen: invite with Copy invite link.", 0);
    }
    add(ROW_GHOSTS, "See-through players",
        "The other players are drawn see-through, so they never hide you or the way ahead.", 0);
    addMore();
}

/* Other ways...: the rooms on this network, watching, and by address */
static void rowsWays(void) {
#ifndef __EMSCRIPTEN__
    if (portLabOn("lan_find")) {
        portLanFindListen();
        if (portLanFindCount() == 0) {
            add(ROW_LAN_NONE, "No rooms on this network",
                "Rooms hosted on this network appear here by themselves, when their host has Show my room on this "
                "network on.",
                0);
        } else {
            lanRooms();
        }
    }
#endif
    if (portLabOn("online_watch")) {
        add(ROW_WATCH, "Watch...",
#ifdef __EMSCRIPTEN__
            "Type a room code: your game follows the host's and watches their battles. You don't play, and your "
            "file isn't shared.",
#else
            "Type a room code or the host's address: your game follows the host's and watches their battles. You "
            "don't play, and your file isn't shared.",
#endif
            0);
    }
#ifndef __EMSCRIPTEN__
    add(ROW_JOIN_ADDRESS, "Join by address...", "Type the host's address (and :port when it isn't 47700).", 0);
    add(ROW_HOST_ADDRESS, "Host by address",
        "Waits on your port: on the same network, or with the port forwarded or a VPN.", 0);
    add(ROW_PORT, "Port", "Hosting by address: the port others connect to.", 0);
#endif
}

static void addFriendsPage(void) {
    if (portFriendsOn()) {
        add(ROW_FRIENDS_PAGE, "Friends...", "Play with a friend again, no code needed.", 0);
    } else if (portFriendsCount() > 0) {
        add(ROW_FRIENDS_PAGE, "Friends...", "People you've played with online, remembered on this device: play "
                                            "with them again.",
            0);
    }
}

static void addHostJoin(void) {
    add(ROW_HOST, "Host a room", "A room with a code for your friends: up to four play.", 0);
    add(ROW_JOIN_CODE, "Join by code...", "Type the room code your friend gives you.", 0);
}

/* Online...: in a room its invitation, else the ways into one */
static void buildOnline(void) {
    char last[16];
    if (inRoom() && roomBack()) {
        addRoomBack();
        addFriendsPage();
        group(SUB_NET, rowsNet, "Online options...", "Streamer mode, see-through players and more.");
        return;
    }
    if (inRoom() && !serviceFailed()) {
        if (roomCode()[0] != '\0') {
            add(ROW_COPY_CODE, "Copy room code", "The room's code to the clipboard.", 0);
            add(ROW_COPY_LINK, "Copy invite link", "A papercut:// link to the clipboard: it opens Paper Cut on this room.", 0);
            if (portFriendsOn() && !portStreamerMode()) {
                add(ROW_QR, "Show QR code", "Your friend scans it with their phone, and Paper Cut opens on this room.", 0);
            }
        }
        addFriendsPage();
        if (ssNetIsHost() && ssNetRoom() && portStateSyncPhase() == PORT_SYNC_LINKED && portLabOn("handoff")) {
            add(ROW_HANDOFF_PAGE, "Pass the room...",
                "Give the room to another player: they host from here, everyone keeps their seat, and you stay as a "
                "guest.",
                0);
        }
        group(SUB_NET, rowsNet, "Online options...", "Streamer mode, see-through players and more.");
        return;
    }
    if (serviceFailed()) {
        add(ROW_RETRY, "Try again", PORT_SYNC_NO_SERVICE, 0);
        add(ROW_GIVE_UP, "Back", "Play on this computer: the room is let go.", 0);
        group(SUB_WAYS, rowsWays, "Other ways...", "On this network, by address, or only to watch.");
        return;
    }
    if (portOnlineMenuHasRelay()) {
        addHostJoin();
        if (lastRoom(last, sizeof(last))) {
            add(ROW_JOIN_LAST, "Last room", "The room you joined last: join it again.", 0);
        }
        add(ROW_LIST, "Room list...", "The rooms open to anyone, and how many play online now.", 0);
    }
    /* (rowsWays listens for rooms on this network: the row says how many) */
    group(SUB_WAYS, rowsWays, "Other ways...", "On this network, by address, or only to watch.");
    group(SUB_NET, rowsNet, "Online options...", "Your name, streamer mode and who can find your room.");
}

/* what can't wait, before the front's own rows: a line that failed, an invite, a room to go back to, a question */
static void frontFirst(void) {
    static char sInvite[16];
    char who[64];
    int seat, hosted = 0;
    if (serviceFailed()) {
        add(ROW_RETRY, "Try again", PORT_SYNC_NO_SERVICE, 0);
        add(ROW_GIVE_UP, "Back", "Play on this computer: the room is let go.", 0);
    }
    addRoomBack();
#ifndef __EMSCRIPTEN__
    if ((portStateSyncPhase() == PORT_SYNC_FAILED || portOnlineJoinSlow()) && portOnlineRefusedNewer()) {
        add(ROW_UPDATE, "Check for updates",
            "Your friend's Paper Cut is newer: {A} asks for the newest version. Once it's found, {A} opens "
            "Settings, General, where New version downloads it.",
            0);
    }
#endif
    if ((portStateSyncPhase() == PORT_SYNC_FAILED && !serviceFailed() && !roomBack()) || portOnlineJoinSlow()) {
        addDiag(); /* (with rows of their own to go on by, those two leave it to Options...) */
    }
    if (!inRoom() && portOnlinePeekInvite(sInvite, sizeof(sInvite))) {
        add(ROW_INVITE, "Join the invite's room", "An invite link came for this room: join it.", 0);
    }
    buildPalFront();
    if (!inRoom() && portStateSyncResumeOffer(NULL, 0, &hosted)) {
        if (hosted) {
            add(ROW_RESUME, "Open your room again",
                "The game closed while you hosted: the same code, and your friends come back to their seats.", 0);
        } else {
            add(ROW_RESUME, "Rejoin the room",
                "The game closed while you were in this room: back in it, in your seat.", 0);
        }
        add(ROW_RESUME_NO, "Forget that room", "It isn't offered again.", 0);
    }
    if (portTogetherSeatAsked(who, sizeof(who), &seat)) {
        add(ROW_ASKED_YES, "Swap seats: yes", "Another player asks for your seat: yours becomes theirs.", 0);
        add(ROW_ASKED_NO, "Swap seats: no", "You keep your seat.", 0);
    }
}

static void buildFront(void) {
    PortPal pal;
    const int linked = inRoom() && portStateSyncPhase() == PORT_SYNC_LINKED;
    const int friends = !inRoom() && palsOn() && palFirst(&pal);
    frontFirst();
    if (linked) {
        add(ROW_PLAYERS, "Players...",
            ssNetIsHost() ? "Everyone in the room: their seat, their computer and their connection. You can remove a "
                            "player."
                          : "Everyone in the room: their seat, their computer and their connection.",
            0);
    }
    if (friends) {
        addFriendsPage();
    }
    add(ROW_INVITE_PAGE, "Online...",
        inRoom() && roomBack() ? "Streamer mode, see-through players and more."
        : inRoom() ? "The room's code, the invite link and your friends."
                 : "Host a room or join one: by code, from the room list, or by address.",
        0);
    if (!inRoom() && !friends) {
        addFriendsPage();
    }
    group(SUB_TEAM, rowsTeam, "Seats...", "Who plays whom, Brothers mode and the team bonus.");
    group(SUB_PLAY, rowsPlay, "Party and more...", "Party games and other ways to play.");
    group(SUB_TOOLS, rowsTools, "Options...", "Settings, help and a report for a problem.");
    if (inRoom() && !serviceFailed() && !roomBack()) { /* (Back, above, is theirs) */
        add(ROW_LEAVE, "Leave the room", "Each of you goes on alone from here, with everything you have now.", linked);
    }
}

/* Hub lobbies...: in one, what to do there first; the other places */
static void buildHubShort(void) {
    const int in = portHubState() == PORT_HUB_IN || portHubState() == PORT_HUB_JOINING;
    int i, n = 0;
    buildHub();
    for (i = 0; i < sCount; i++) { /* (See-through players is in Online options...; the hub this game is in, above) */
        if (sRows[i].kind == ROW_GHOSTS || (in && sRows[i].kind == ROW_HUB_JOIN && sRows[i].arg == portHubPlace())) {
            continue;
        }
        sRows[n++] = sRows[i];
    }
    sCount = n;
}

/* the page sSub's rows, when it is one of these; 0: one of the others */
static int buildShort(void) {
    if (!pagesOn()) {
        return 0;
    }
    switch (sSub) {
        case SUB_MAIN:
            buildFront();
            return 1;
        case SUB_INVITE:
            buildOnline();
            return 1;
        case SUB_HUB:
            buildHubShort();
            return 1;
        case SUB_TEAM:
            rowsTeam();
            return 1;
        case SUB_PLAY:
            rowsPlay();
            return 1;
        case SUB_TOOLS:
            rowsTools();
            return 1;
        case SUB_WAYS:
            rowsWays();
            return 1;
        case SUB_NET:
            rowsNet();
            return 1;
        default:
            return 0;
    }
}

/* tests ($TTYD_MENU_CRAWL=online): the front, then each short page; 1: all of them seen */
static int crawlShort(WindowWork* wp, int* at) {
    static const struct {
        int sub;
        const char* name;
    } kPages[] = {{SUB_MAIN, "online"},          {SUB_INVITE, "online_invite"}, {SUB_TEAM, "online_seats"},
                  {SUB_PLAY, "online_more"},     {SUB_TOOLS, "online_tools"},   {SUB_WAYS, "online_ways"},
                  {SUB_NET, "online_options"}};
    const int n = (int)(sizeof(kPages) / sizeof(kPages[0]));
    if (*at < n && !portMenuCrawlPad(wp, kPages[*at].name, sAllCount + sPages + 1) && ++*at < n) {
        goSub(kPages[*at].sub, -1, -1);
        build();
    }
    return *at >= n;
}
