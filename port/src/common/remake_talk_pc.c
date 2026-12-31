/* The remake's text voices (port/remake_talk.h).
 *
 * Whose voice a message has is read from the player's own files with the sound tables (remake_sound_tables.h
 * rsSpeakerVoice): the NPC tribes', the partners' and the battle units' records name one each, and a text that nobody
 * in the room says belongs to somebody by its label (a letter, a chest demon, the X-Naut computer). How it sounds is
 * the voice's own row: the time between two blips, its volume and pitch, how many at once (remake_sound_play.h).
 *
 * A window's blips go through the game's own effect (SFX_MESSAGE1_1 on its slot, its volume, its place in the room),
 * so with the remake's off nothing here is heard; a letter's loop and the ghost voice, which the game has nothing for,
 * have none of the game's slots. */
#include "port/remake_talk.h"

#include "port/bg_write.h"
#include "port/menu_tap.h"
#include "port/pm64.h"
#include "port/remake_names.h"
#include "port/remake_sfx.h"
#include "port/remake_text.h"
#include "port/remake_text_lang.h"
#include "port/shown_text.h"
#include "port/spm.h"
#include "port/superluigi.h"
#include "port/tr.h"

#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "data/npc_data.h"
#include "driver/msgdrv.h"
#include "driver/npcdrv.h"
#include "driver/swdrv.h"
#include "driver/windowdrv.h"
#include "manager/fontmgr.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mariost.h"
#include "party.h"
#include "pmario_sound.h"

#include "remake_msg_voice.h"
#include "remake_sound_tables.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BLIP 0x20044 /* (SFX_MESSAGE1_1) */
#define VOICE_SYSTEM "#h010b897795dc257f"
#define VOICE_LETTER "#h0b29fa9ba0e526c2"
#define VOICE_GHOST "#he07c192a05265637"
#define VOICE_QUEEN "#h8415eaf08294a117"
#define VOICE_POSSESSED "#h78dc05c04c5e1da0"
#define VOICE_DOOPLISS "#h380dcef058101750"
#define VOICE_CHAMPION "#h1e5d1846f7fdfcbb"
#define VOICE_CHAMPION_BEATEN "#hc7d0bd03ae6168fe"

/* the partners by the game's party number, as both games name them (UTF-8; compared, never drawn) */
/* font_chars: off */
static const char* const kPartner[] = {
    NULL,
    "\xe3\x82\xaf\xe3\x83\xaa\xe3\x82\xb9\xe3\x83\x81\xe3\x83\xbc\xe3\x83\x8c",             /* Goombella */
    "\xe3\x83\x8e\xe3\x82\xb3\xe3\x82\xbf\xe3\x83\xad\xe3\x82\xa6",                         /* Koops */
    "\xe3\x83\x90\xe3\x83\xac\xe3\x83\xab",                                                 /* Bobbery */
    "\xe3\x83\x81\xe3\x83\x93\xe3\x83\xa8\xe3\x83\x83\xe3\x82\xb7\xe3\x83\xbc",             /* Yoshi */
    "\xe3\x82\xaf\xe3\x83\xa9\xe3\x82\xa6\xe3\x83\x80",                                     /* Flurrie */
    "\xe3\x83\x93\xe3\x83\x93\xe3\x82\xa2\xe3\x83\xb3",                                     /* Vivian */
    "\xe3\x83\x81\xe3\x83\xa5\xe3\x83\x81\xe3\x83\xa5\xe3\x83\xaa\xe3\x83\xbc\xe3\x83\x8a", /* Ms. Mowz */
};
/* font_chars: on */

/* whose a text is, as the player's text project names them (rtNameKey's hash of the name), and their voice's key or the
   partner. Those that aren't here have the system's voice */
static const struct {
    unsigned long long who;
    const char* voice; /* "" silent (the tables have none for it) */
    int partner;
} kOwner[] = {
    {0x4ce6531fbfddd605ull, VOICE_LETTER, 0},         /* something read */
    {0x9c675f8a72d49781ull, "#haf9bb0f09b4acb4b", 0}, /* a Thwomp */
    {0xd658c57c7e62ea53ull, "#h9b4f68bf783de90d", 0}, /* the mechanical one */
    {0x6cede719e20c6b43ull, "#h267a53f04e095406", 0}, /* TEC */
    {0x4c3dded8ae8ffc4full, "#hdfc26d89981e7a66", 0}, /* the chest demons: thin, */
    {0xb60e2d73bc0d189dull, "#h5b747bdd255698b6", 0}, /* the plane's, */
    {0x8525cfdfa85e97c6ull, "#ha6f56c829e668b77", 0}, /* the tube's, */
    {0x27e44ed8997d5677ull, "#h03791d89aca6f54e", 0}, /* the boat's */
    {0x6d001408f99c2fb4ull, "#hb2b8c59c9ad43d1d", 0}, /* Peach's mail */
    {0xa36f23aabd346c13ull, "#h84502cf082c68984", 0}, /* Bowser */
    {0xb0ebc8eb41387266ull, "#h477402f0603d7139", 0}, /* Peach */
    {0x7c68b859a974731dull, "#h3545e8d42aeae4d6", 0}, /* the X-Naut base's system */
    {0xeccd05955adb76bcull, "", 0},                   /* a poster */
    {0x48060d4c8c1c3676ull, NULL, 1},
    {0xce872bc8d5e79c04ull, NULL, 2},
    {0xd30ed0538fdf2d31ull, NULL, 3},
    {0x3b7a8c8fcd7afba9ull, NULL, 4},
    {0x5e7b43fb85d0175eull, NULL, 5},
    {0x249b5eeb0343059aull, NULL, 6},
    {0x3192d9102ea15993ull, NULL, 7},
};

typedef struct Talk {
    const MsgWinData* data; /* NULL free */
    unsigned born;
    int own;          /* 0: the game's way for this window */
    char voice[72];   /* "" silent */
    char label[128];  /* the script's label of its message, "" not known */
    char chosen[72];  /* the voice the script chose for it (remake_msg_voice.h), "" none */
    struct {
        char voice[72]; /* from here on: */
        int page;    /* this page (-1: the message as a whole), */
        int letters; /* so many letters into it */
    } turn[6];
    int turns, turned, printed, onPage; /* (letters printed: of the message, of its page) */
    int letter;       /* a letter's running sound */
    int ghost;        /* the ghost voice at each page's start */
    int hint;         /* a partner's field Tattle: its softer form */
    int loop;         /* the running sound's handle, 0 none */
    int page;         /* the page its marks below are for */
    int spoke;        /* a blip sounded on it */
    OSTime last;      /* the game time of the last one: one a frame */
} Talk;
static Talk sTalk[8];
static unsigned sBorn;

static int switchedOn(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_SND_TALK");
        on = e == NULL || e[0] != '0';
    }
    return on;
}

static int logOn(void) {
    static int on = -1;
    if (on < 0) {
        const char* e = getenv("TTYD_REMAKE_SFX_LOG");
        on = e != NULL && e[0] == '1';
    }
    return on;
}

/* ---- Whose voice ---- */

static const char* partnerVoice(int id) {
    return id >= 1 && id < (int)(sizeof(kPartner) / sizeof(kPartner[0])) ? rsSpeakerVoice(RS_SPEAKER_PARTY, kPartner[id])
                                                                         : NULL;
}

/* a partner of another game (or one of Luigi's) in id's place: today's blips stay theirs */
static int guest(int id) {
    return portPm64PartnerOn(id) || portSpmPixlOnHost(id) > 0 || portLuigiPartnerWorn(id);
}

static const char* tribeVoice(const NpcTribeInfo* tribe) {
    const char *name, *voice;
    int i, kind;
    for (i = 0; (kind = rsSpeakerRow(i, &name, &voice)) != 0; i++) {
        char sjis[96];
        if (kind != RS_SPEAKER_NPC) {
            continue;
        }
        portTextSjis(name, sjis, sizeof(sjis));
        if (sjis[0] != '\0' && strcmp(sjis, tribe->nameJp) == 0) {
            return voice;
        }
    }
    return NULL;
}

static unsigned long long hashOf(const char* s) {
    char key[20];
    return strtoull(rtNameKey(s, key) + 2, NULL, 16);
}

/* the voice of who a text belongs to, by its label (a text the remake keeps in numbered parts: its first part's) */
static const char* ownerVoice(const char* label) {
    static const char* const kPart[] = {"", "_00", "_01"};
    const char* who = NULL;
    size_t i;
    for (i = 0; label != NULL && who == NULL && i < 3; i++) {
        char part[160];
        snprintf(part, sizeof(part), "%s%s", label, kPart[i]);
        who = rsSpeakerVoice(RS_SPEAKER_TEXT, part);
    }
    for (i = 0; who != NULL && i < sizeof(kOwner) / sizeof(kOwner[0]); i++) {
        if (kOwner[i].who == hashOf(who)) {
            const char* v = kOwner[i].voice != NULL ? rtNameOf(kOwner[i].voice) : partnerVoice(kOwner[i].partner);
            return v != NULL ? v : "";
        }
    }
    return rtNameOf(VOICE_SYSTEM);
}

/* a battle unit's; NULL: not one of the remake's units */
static const char* unitVoice(const MsgWinData* data, char* buf, size_t size) {
    const BattleUnit* unit = _battleWorkPointer != NULL ? BattleGetUnitPtr(_battleWorkPointer, data->unitId) : NULL;
    char names[640];
    const char *voice = NULL, *p;
    int beaten;
    if (unit == NULL || !portRemakeBridgeUnitNames((int)unit->currentKind, names, sizeof(names))) {
        return NULL;
    }
    beaten = unit->currentHp <= 0;
    for (p = names; voice == NULL && *p != '\0';) {
        const size_t n = strcspn(p, " ");
        char one[96];
        snprintf(one, sizeof(one), "%.*s", (int)n, p);
        p += n + (p[n] == ' ');
        voice = rsSpeakerVoice(RS_SPEAKER_UNIT, one);
        if (voice != NULL && beaten && strncmp(one, "UNITKIND_ENEMY_FAKER_", 21) == 0) {
            voice = rtNameOf(VOICE_DOOPLISS); /* (his own again) */
        } else if (voice != NULL && strcmp(one, "UNITKIND_ENEMY_BLACK_PEACH") == 0) {
            voice = rtNameOf(VOICE_POSSESSED);
        }
    }
    if (voice == NULL || voice[0] == '\0') {
        return voice;
    }
    if (beaten && rtNameEq(VOICE_CHAMPION, voice)) {
        voice = rtNameOf(VOICE_CHAMPION_BEATEN);
    }
    if (rtNameEq(VOICE_QUEEN, voice) && _battleWorkPointer->turnCount <= 1 && unit->currentHp >= unit->maxHp) {
        voice = rtNameOf(VOICE_POSSESSED); /* (as the fight begins) */
    }
    if (unit->sizeChangeTurns != 0 && unit->sizeChangeStrength != 0) {
        snprintf(buf, size, "%s%s", voice, unit->sizeChangeStrength > 0 ? "_Big" : "_Small");
        if (portRemakeSfxHas(buf)) {
            return buf;
        }
    }
    return voice;
}

/* the row a script's choice has for this message here: its story, its place, its speaker */
static const RmvRow* rowOf(const char* label, int stop, const char* speaker) {
    const int story = swStoryPeek();
    const RmvRow *r, *best = NULL;
    int i;
    for (i = 0; label != NULL && label[0] != '\0' && (r = rmvRow(label, i)) != NULL; i++) {
        char who[96];
        if (r->stop != stop || story < r->lo || story > r->hi ||
            (r->area[0] != '\0' && strncmp(gp->currentAreaName, r->area, 3) != 0)) {
            continue;
        }
        if (r->who[0] != '\0') {
            portTextSjis(r->who, who, sizeof(who));
            if (strcmp(who, speaker) != 0) {
                continue;
            }
        }
        if (best == NULL || (best->who[0] == '\0' && r->who[0] != '\0')) {
            best = r;
        }
    }
    return best;
}

/* the player's text of a message with its stop marks and page ends found (portRemakeTextGetEx's tag way) */
static int markTag(void* user, int close, int group, int type, const unsigned char* params, int size, char* out,
                   size_t outSize) {
    (void)user;
    (void)params;
    (void)size;
    if (close || outSize < 1 || !((group == 1 && type == 1) || (group == 0 && type == 4))) {
        return 0;
    }
    out[0] = group == 1 ? 1 : 2;
    return 1;
}

/* where the message's voice changes: at the letters before each stop mark in the text shown, or (the GameCube's text,
   whose words are nearly the same) so far into the mark's page, when both have the same pages */
static void findTurns(Talk* t, const MsgWinData* data) {
    const int remakes = portRemakeTextLangActive();
    int part, stop = 0, letters = 0, before = 0, page = 0, pages = 1, i, n = 0;
    t->turns = t->turned = t->printed = t->onPage = 0;
    for (i = 1; i <= 12 && n == 0; i++) {
        n += rowOf(t->label, i, data->speakerName) != NULL;
    }
    if (n == 0) {
        return;
    }
    n = 0;
    for (part = -1; part < 20; part++) { /* (whole, else in its numbered parts) */
        static char text[8192];
        char label[160];
        const char* p;
        snprintf(label, sizeof(label), part < 0 ? "%s" : "%s_%02d", t->label, part);
        if (portRemakeTextGetEx(portShownLanguage(NULL), NULL, label, PORT_REMAKE_TAGS_DROP,
                                markTag, NULL, text, sizeof(text)) < 0) {
            if (part > 0) {
                break;
            }
            continue;
        }
        for (p = text; *p != '\0'; p++) {
            const unsigned char c = (unsigned char)*p;
            if (c == 1) {
                const RmvRow* r = rowOf(t->label, ++stop, data->speakerName);
                if (r != NULL && n < 6) {
                    snprintf(t->turn[n].voice, sizeof(t->turn[n].voice), "%s", r->voice);
                    t->turn[n].page = remakes ? -1 : page;
                    t->turn[n++].letters = remakes ? letters : letters - before;
                }
            } else if (c == 2) {
                page++;
                before = letters;
            } else if (strncmp(p, "\xe3\x80\x80", 3) == 0) {
                p += 2; /* (a wide space) */
            } else if (c > ' ' && (c & 0xC0) != 0x80) {
                letters++;
            }
        }
        if (part < 0) {
            break;
        }
    }
    for (i = 0; i < VERSION_PICK(0x500, 0xA00) && data->entries[i].glyph != MSG_GLYPH_END; i++) {
        pages += data->entries[i].glyph == MSG_GLYPH_KEY;
    }
    /* (the last page's own wait may or may not be marked in either) */
    t->turns = remakes || abs(pages - (page + 1)) <= 1 ? n : 0;
}

/* the window's voice: 0 the game's way */
static int choose(Talk* t, const MsgWinData* data) {
    const char* who = data->speakerName;
    const char* text = t->label[0] != '\0' ? t->label : data->tag;
    const char* voice = NULL;
    char big[72];
    if (data->flags & MSG_WIN_FLAG_BATTLE_UNIT) {
        voice = unitVoice(data, big, sizeof(big));
        if (voice == NULL) {
            return 0;
        }
    } else if (strcmp(who, "party") == 0 || strcmp(who, "extparty") == 0) {
        const PartyEntry* p = partyGetPtr(who[0] == 'p' ? marioGetPartyId() : marioGetExtraPartyId());
        const int id = p != NULL ? (int)p->currentMemberId : 0;
        voice = partnerVoice(id);
        if (id == 0) {
            voice = ownerVoice(text);
        } else if (voice == NULL || guest(id)) {
            return 0;
        }
        t->hint = data->tag != NULL && strncmp(data->tag, "msg_kuri_", 9) == 0;
    } else if (who[0] != '\0' && strcmp(who, "mario") != 0) {
        const NpcEntry* npc = npcNameToPtr_NoAssert(who);
        voice = npc != NULL && npc->tribe != NULL ? tribeVoice(npc->tribe) : NULL;
        if (voice == NULL) { /* (a tribe the remake doesn't have: by its model, else the system's) */
            portRemakeSfxSpeaker(who);
            voice = portRemakeSfxSpeakerNow();
        }
        if (voice[0] == '\0') {
            voice = rtNameOf(VOICE_SYSTEM);
        }
    } else if (data->portText) {
        return 0; /* (Paper Cut's own text) */
    } else {
        voice = ownerVoice(text);
    }
    if (t->chosen[0] != '\0') {
        voice = t->chosen;
    }
    if (rtNameHasKey(voice)) {
        return 0; /* (the player's copy has no such name) */
    }
    snprintf(t->voice, sizeof(t->voice), "%s", voice);
    return 1;
}

/* ---- Playing it ---- */

static void silence(Talk* t) {
    if (t->loop != 0) {
        portRemakeSfxOwnStop(t->loop);
        t->loop = 0;
    }
}

static Talk* talkOf(const MsgWinData* data) {
    int i, k = 0;
    for (i = 0; i < 8; i++) {
        if (sTalk[i].data == data) {
            return &sTalk[i];
        }
        k = sTalk[i].born < sTalk[k].born ? i : k;
    }
    silence(&sTalk[k]);
    memset(&sTalk[k], 0, sizeof(sTalk[k]));
    sTalk[k].data = data;
    sTalk[k].born = ++sBorn;
    sTalk[k].page = -1;
    return &sTalk[k];
}

static void settle(Talk* t) {
    char key[20];
    if (t->voice[0] != '\0' && !portRemakeSfxHas(t->voice)) {
        static char sSaid[8][72];
        static int sSaidN;
        int i;
        for (i = 0; i < sSaidN && strcmp(sSaid[i], t->voice) != 0; i++) {
        }
        if (i == sSaidN && sSaidN < 8) {
            snprintf(sSaid[sSaidN++], sizeof(sSaid[0]), "%s", t->voice);
            printf("[remake talk] a voice the sound tables don't have, silent as in the remake: %s\n",
                   rtNameKey(t->voice, key));
            portLogFlushSoon();
        }
        t->voice[0] = '\0';
    }
    t->letter = rtNameEq(VOICE_LETTER, t->voice);
    t->ghost = rtNameEq(VOICE_QUEEN, t->voice) || rtNameEq(VOICE_POSSESSED, t->voice);
    if (logOn()) {
        const MsgWinData* d = t->data;
        printf("[remake talk] %s by %s: %s\n", d->tag != NULL ? d->tag : "?",
               d->flags & MSG_WIN_FLAG_BATTLE_UNIT ? "a unit" : d->speakerName[0] != '\0' ? "someone" : "nobody",
               !t->own ? "the game's way" : t->voice[0] != '\0' ? rtNameKey(t->voice, key) : "silent");
        portLogFlushSoon();
    }
}

/* the voice's form with this ending (none in the tables: silent there, as the remake is), its level the voice's own */
static void blip(const Talk* t, const MsgWinData* data, const char* ending, int small) {
    char name[96];
    snprintf(name, sizeof(name), "%s%s", t->voice, ending);
    if (!portRemakeSfxVoice(name, t->voice)) {
        return;
    }
    if (small && data->window != NULL && !(data->window->tailMode & 0x10)) {
        Vec at = data->window->speakerPos;
        psndSFXOnEx_3D(SFX_NAME_WORD(BLIP), &at, data->talkVolume, 0xFF, 0, 0x10);
    } else {
        psndSFXOnVol(SFX_NAME_WORD(BLIP), data->talkVolume);
    }
    portRemakeSfxVoice(NULL, NULL);
}

/* a letter no blip goes with, and that ends a letter's running sound: a full stop, an ellipsis, a middle dot */
static int stopGlyph(unsigned glyph) {
    static int sLanguage = -1;
    static unsigned sStop[5];
    int i;
    if (sLanguage != (int)gp->language) {
        sLanguage = (int)gp->language;
        sStop[0] = hankakuSearch('.');
        sStop[1] = kanjiSearch(0x8142);
        sStop[2] = kanjiSearch(0x8144);
        sStop[3] = kanjiSearch(0x8163);
        sStop[4] = kanjiSearch(0x8145);
    }
    for (i = 0; i < 5; i++) {
        if (glyph == sStop[i]) {
            return 1;
        }
    }
    return 0;
}

int portRemakeTalkChar(MsgWinData* data, const MsgChar* letter) {
    const int type = data->window != NULL ? data->window->type : 0;
    const int small = type == 1;
    Talk* t;
    if (!switchedOn() || !portRemakeSfxActive() || !rsTablesReady()) {
        return 0;
    }
    t = talkOf(data);
    if (t->page > data->curPage) { /* (told again from its first page) */
        t->page = -1;
    }
    if (t->page < 0) {
        t->turned = t->printed = t->onPage = 0;
        t->own = choose(t, data);
        settle(t);
    }
    if (t->page != data->curPage) {
        silence(t);
        t->page = data->curPage;
        t->spoke = t->onPage = 0;
        if (t->own && t->ghost && !small) {
            portRemakeSfxOwn(rtNameOf(VOICE_GHOST), t->voice, BLIP, data->talkVolume);
        }
    }
    if (!t->own || data->portShout) {
        return 0;
    }
    while (t->turned < t->turns &&
           (t->turn[t->turned].page < 0 ? t->printed >= t->turn[t->turned].letters
                                        : t->page > t->turn[t->turned].page ||
                                              (t->page == t->turn[t->turned].page && t->onPage >= t->turn[t->turned].letters))) {
        silence(t);
        snprintf(t->voice, sizeof(t->voice), "%s", t->turn[t->turned++].voice);
        settle(t);
    }
    t->printed += (letter->value & (MSG_CHAR_TALK | MSG_CHAR_DOT)) != 0;
    t->onPage += (letter->value & (MSG_CHAR_TALK | MSG_CHAR_DOT)) != 0;
    if (stopGlyph(letter->glyph)) {
        silence(t);
        return 1;
    }
    if (!(letter->value & (MSG_CHAR_TALK | MSG_CHAR_DOT)) || t->voice[0] == '\0') {
        return 1;
    }
    if (t->letter) {
        if (t->loop == 0 || !portRemakeSfxOwnPlays(t->loop)) {
            t->loop = portRemakeSfxOwn(t->voice, NULL, BLIP, data->talkVolume);
            t->loop = t->loop > 0 ? t->loop : 0;
        }
        return 1;
    }
    if (t->last == gp->renderTime && t->spoke) {
        return 1; /* (one a frame; the voice's own row spaces them further) */
    }
    if (small) {
        if (!portMenuOpen()) {
            blip(t, data, "_Mini", 1);
        }
    } else if (data->flags & MSG_WIN_FLAG_FAST) { /* (the page completed by a press: its short form, if it hadn't begun) */
        if (!t->spoke && type != 2 && type != 4 && type != 7) {
            blip(t, data, t->hint ? "_Hint_Short" : "_Short", 0);
        }
    } else {
        char soft[96];
        snprintf(soft, sizeof(soft), "%s_Hint", t->voice);
        blip(t, data, t->hint && portRemakeSfxHas(soft) ? "_Hint" : "", 0);
    }
    t->spoke = 1;
    t->last = gp->renderTime;
    return 1;
}

static char sLabel[128];

void portRemakeTalkLabel(const char* label) {
    snprintf(sLabel, sizeof(sLabel), "%s", label != NULL ? label : "");
}

static void labelled(Talk* t, const MsgWinData* data, const char* label) {
    const RmvRow* r;
    int i;
    snprintf(t->label, sizeof(t->label), "%s", label);
    t->chosen[0] = '\0';
    t->turns = t->turned = 0;
    if (!rmvReady() || (data->flags & MSG_WIN_FLAG_BATTLE_UNIT)) {
        return;
    }
    if ((r = rowOf(label, 0, data->speakerName)) == NULL) {
        r = rowOf(data->tag, 0, data->speakerName); /* (a partner's own line) */
    }
    for (i = 0; r == NULL && i < 2; i++) { /* (a text the remake keeps in numbered parts: its first part's) */
        char part[160];
        snprintf(part, sizeof(part), "%s_%02d", label, i);
        r = rowOf(part, 0, data->speakerName);
    }
    snprintf(t->chosen, sizeof(t->chosen), "%s", r != NULL ? r->voice : "");
    findTurns(t, data);
}

void portRemakeTalkOpened(MsgWinData* data) {
    portRemakeTalkClosed(data);
    if (switchedOn() && portRemakeSfxActive() && rsTablesReady()) {
        labelled(talkOf(data), data, sLabel);
    }
    sLabel[0] = '\0';
}

void portRemakeTalkAdded(MsgWinData* data, const char* label) {
    if (label != NULL && switchedOn() && portRemakeSfxActive() && rsTablesReady() && rmvReady() &&
        rowOf(label, 0, data->speakerName) != NULL) { /* (else the window keeps its voice) */
        Talk* t = talkOf(data);
        silence(t);
        labelled(t, data, label);
        t->page = -1;
    }
}

void portRemakeTalkStop(MsgWinData* data) {
    int i;
    for (i = 0; i < 8; i++) {
        if (sTalk[i].data == data) {
            silence(&sTalk[i]);
        }
    }
}

void portRemakeTalkClosed(MsgWinData* data) {
    int i;
    for (i = 0; i < 8; i++) {
        if (sTalk[i].data == data) {
            silence(&sTalk[i]);
            memset(&sTalk[i], 0, sizeof(sTalk[i]));
        }
    }
}
