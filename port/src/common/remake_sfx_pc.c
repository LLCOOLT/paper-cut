/* Remake sound effects (port/include/port/remake_sfx.h): the Switch remake's waves from the player's own sound
 * archive in place of the game's sound effects, slot by slot, as pm64_sfx_pc.c does for Paper Mario 64's. */
#include "port/remake_sfx.h"
#include "port/remake_names.h"

#include "port/audio_mix.h"
#include "port/bg_write.h"
#include "port/file_pc.h"
#include "port/labs.h"
#include "port/menu_tap.h"
#include "port/nx_audio.h"
#include "port/nx_sound_archive.h"
#include "port/play_as_voice.h"
#include "port/practice.h"
#include "port/remake_music.h"
#include "port/remake_elf.h"
#include "port/remake_reverb.h"
#include "port/remake_limiter.h"
#include "port/remake_snd_env.h"
#include "port/remake_toggle.h"
#include "port/settings.h"
#include "port/sfx_levels.h"
#include "port/sound_shuffle.h"
#include "port/ui_kit.h"

#include "cam_road.h"
#include "driver/camdrv.h"
#include "driver/animdrv.h"
#include "driver/npcdrv.h"
#include "driver/seqdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mario.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "pmario_sound.h"

#include "remake_sound_play.h"
#include "remake_msg_voice.h"
#include "remake_sound_tables.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SLOTS 40        /* pmario_sound.c's effect slots */
#define OWN_SLOTS 24    /* and those of the remake's sounds that have none of the game's (portRemakeUiSfx) */
#define VOICES 96       /* (a sound of the remake's is up to RSP_LAYERS of them) */
#define RATE 32000       /* the mixer's */
#define LIST 0x2000      /* pmario_sound.c's sound list indices */
#define CACHE_BYTES (48u << 20)
#define MAX_FRAMES (48000u * 60u) /* (a wave longer than a minute isn't a sound effect) */
#define FADE_FRAMES 320  /* 10 ms out on a stop */
#define LEVEL 0.9f       /* the remake's waves brought to the game's effects' loudness */
#define SAME_WAVE 4      /* voices of one wave at once: a fifth fades the oldest out (our own cap) */

const char* portRemakeSfxPair(const char* gcName, char* buf, unsigned bufSize) {
    size_t i;
    if (gcName == NULL || gcName[0] == '\0') {
        return NULL;
    }
    for (i = 0; i < (size_t)kPortRemakeSfxPairCount; i++) {
        if (strcmp(kPortRemakeSfxPairs[i].gc, gcName) == 0) {
            return rtNameOf(kPortRemakeSfxPairs[i].remake); /* (a key: port/remake_names.h) */
        }
    }
    /* the remake kept the game's own name for some (the voices): "SFX_X" is its "SE_X" */
    if (strncmp(gcName, "SFX_", 4) == 0 && buf != NULL && bufSize > 0) {
        snprintf(buf, bufSize, "SE_%s", gcName + 4);
        return buf;
    }
    return NULL;
}

/* ---- Text blips by who talks ---- */

#define BLIP_NAME "SFX_MESSAGE1_1" /* msgdrv.c's talking blip */
static char sSpeakerBlip[96];       /* the remake's blip for who talks now, "" the game's */
static char sLastBlip[96];          /* the last one looked up in the archive, and its sound */
static int sLastBlipPick = -1;

void portRemakeSfxSpeaker(const char* npcName) {
    /* the speaker's model, by its model file's name ("c_kinopio"), then its tribe's, then its first animation
       group's (the key this table was read by first: Rogueport's innkeeper's group is "pPlane9", her file
       c_gshop_w); the first of them with a row wins */
    const char* model[3] = {NULL, NULL, NULL};
    NpcEntry* npc;
    int i, k;
    sSpeakerBlip[0] = '\0';
    if (npcName == NULL || npcName[0] == '\0') {
        return;
    }
    npc = npcNameToPtr_NoAssert(npcName);
    if (npc == NULL) {
        return;
    }
    if (npc->poseId >= 0) {
        const AnimationPoseData* data = animPoseGetAnimBaseDataPtr(npc->poseId);
        model[0] = data != NULL ? data->fileName : NULL;
        model[2] = animPoseGetGroupName(npc->poseId, 0);
    }
    if (npc->tribe != NULL) {
        model[1] = npc->tribe->modelName;
    }
    for (k = 0; k < 3; k++) {
        if (model[k] == NULL || model[k][0] == '\0') {
            continue;
        }
        for (i = 0; i < kPortRemakeSfxBlipCount; i++) {
            if (strncmp(model[k], kPortRemakeSfxBlips[i].gc, strlen(kPortRemakeSfxBlips[i].gc)) == 0) {
                snprintf(sSpeakerBlip, sizeof(sSpeakerBlip), "%s", rtNameOf(kPortRemakeSfxBlips[i].remake));
                return;
            }
        }
    }
}

const char* portRemakeSfxSpeakerNow(void) {
    return sSpeakerBlip;
}

static char sSpeakerPlain[96]; /* (sSpeakerBlip is a quieter form of this one, whose level it is set by; "" of none) */

int portRemakeSfxHas(const char* name) {
    return rsTablesReady() && rspFind(name) >= 0;
}

int portRemakeSfxVoice(const char* name, const char* plain) {
    const int there = name != NULL && portRemakeSfxHas(name);
    snprintf(sSpeakerBlip, sizeof(sSpeakerBlip), "%s", there ? name : "");
    snprintf(sSpeakerPlain, sizeof(sSpeakerPlain), "%s", there && plain != NULL ? plain : "");
    return there;
}

/* ---- The archive and its waves (game thread) ---- */

typedef struct Wave {
    int sound;        /* the archive's index, -1 free */
    short* pcm;       /* interleaved stereo */
    unsigned frames;
    unsigned loopStart, loopEnd; /* loopEnd 0: none */
    int rate;
    float gain;       /* the archive's volume (127 unity) */
    float pitch;
    float octave;     /* played this far from its own pitch (its voice's: rsVoicePitch), in the pcm's rate already */
    float filter[3];  /* its voice's filters, in the pcm already: low-pass, high-pass, band-pass amounts */
    unsigned duck;    /* the remake's kinds of music duck it fires while it plays (port/include/port/remake_music.h) */
    float peakAll;    /* its loudest sample anywhere (the louder side) */
    float rmsHead;    /* its RMS over PARITY_MS from its first heard sample (the louder side, loops followed) */
    float loud;       /* its loudness as the game's sounds are measured (port/include/port/sfx_levels.h) */
    float send[2];    /* how much of it goes to the room's effect, buses A and B (port/include/port/remake_reverb.h) */
    int users;        /* voices playing it (the mixer's; under the lock) */
    unsigned gen;     /* archive generation (dropAll) */
    unsigned lastUse;
} Wave;

static char sLock;
#define LOCK() while (__atomic_test_and_set(&sLock, __ATOMIC_ACQUIRE))
#define UNLOCK() __atomic_clear(&sLock, __ATOMIC_RELEASE)

static NxSar* sSar;
static int sSarTried;  /* 1 opened or failed; the folder's generation it was for */
static char sSarFolder[1024];
static Wave sWaves[1024]; /* (a varied sound has several) */
static size_t sCacheBytes;
static unsigned sArchiveGen;
static unsigned sClock;
/* per sound list index: the remake's sound (>= 0), -1 none, -2 not looked up yet; and its log done */
static int sPick[LIST];
static unsigned char sLogged[LIST];
static unsigned char sPitchKnown[LIST]; /* (its voice's pitch looked up: sPickPitch) */
static int sPickReady;
/* Made before the data they hang on (port/remake_names.h, remake_sound_tables.h): the pairs, scenes and blips are
   keys until the player's names are known (a first launch with only the remake's soundtrack on makes them on a
   thread of their own, about a minute), and each wave's ducking comes from the sound tables, which wait for them. A
   pick that missed then, or a wave cached without its tables, isn't kept as the answer: looked up again, or its
   ducking read again, once they are there (portRemakeSfxFrame) */
static int sPickStale;
static int sDuckStale;
/* Footsteps on the floor: the remake picks a step by the floor's material. Mario's steps (the game picks one per
 * floor; the table pairs them to SE_SNK_FS_<material>_n) say what the floor is, and the small and mid-size feet of
 * everyone else (SE_CMN_Small_FS_/SE_CMN_Mid_FS_<material>n in the table) take that floor's sound when the remake
 * has it. Per sound list index: 1 Mario's step, 2 a foot that follows the floor, and the table's name for it. */
static signed char sStep[LIST];
/* The check against the game's own sound (salPcTagPeakTake: its voices run silently under the remake's): a remake
   sound that came out more than PARITY_DB quieter than the game's, or silent, where the game's is heard, is logged
   and from then on that sound plays the game's. Per sound list index: 1 fell back. */
#define PARITY_DB 10.0f
#define PARITY_HEARD 33 /* (an RMS of -60 dBFS: the game's is heard) */
#define PARITY_MS 250 /* (the window both are measured over, from first heard: hw_pcmixer.h SAL_PC_TAG_MS) */
static unsigned sMixFrame; /* (the mixer's frames) */
static unsigned char sQuiet[LIST];
/* Each remake sound brought to the game's loudness for that sound: the gain learned the first time both play
   (their RMS over PARITY_MS; 0 not learned yet), kept in the user folder's LEVELS_FILE (made on this device). */
#define MATCH_MIN 0.25f /* (-12 dB) */
#define MATCH_MAX 4.0f  /* (+12 dB) */
#define MATCH_PEAK 29000.f /* (no boost past about -1 dBFS) */
#define LEVELS_FILE "remake_sfx_levels8.txt" /* (8: a sound's layers measured together.) */ /* (2: learned from the whole wave; the first file's boosts were
                                                learned from a part cut short and are dropped. 3: none learned
                                                from a game sound cut short (parityCheck); 2's cuts dropped.
                                                4: the volume on MusyX's curve, not a straight line. 5: pairs
                                                repaired (Yoshi's flutter and steps, playtest 4): 4's gains were
                                                learned for the waves they had before. 6: the Star Powers' presses
                                                repaired (0.7.1), likewise. 7: the voices' own pitch (0.7.1): a gain learned at
                                                another speed is another measure's) */
static float sMatch[LIST];
static int sTop[LIST]; /* the remake's own row for it (remake_sound_play.h): -1 none, its one wave; -2 not looked up */
static int sQuietRead;
#define QUIET_FILE "remake_sfx_quiet.txt" /* (the user folder's: the sounds that fell back, one name a line, made on
                                             this device by the check, so they play right from the start next time) */

static void quietPath(char* out, size_t size) {
    snprintf(out, size, "%s/%s", portPracticeUserDir(), QUIET_FILE);
}

/* A sound whose own game entry is silent (volume 0: Mario's field and battle jumps, Doopliss-as-Mario's jump) has
   nothing of the game's to fall back to or to match: the game's sound for it is silence, the remake's its only one.
   What the slot's measure hears for it is another voice started on the same frame (the jump's voice clip: up to
   -22 dB where the jump's own is -90), so a check against it misjudged the jump as too quiet, and from then on, on
   that device, Mario's jumps were silent (the quiet list), or learned a gain from that other voice. Such a sound is
   never judged, learned, nor sent back to the game's */
static int gameSilent(int index) {
    unsigned fx;
    int vol = 127, pitch;
    return index >= 0 && portPsndSfxInfo(index, &fx, &vol, &pitch) && vol == 0;
}

/* the sounds that fell back before, by name */
static void quietRead(void) {
    char path[1200], line[128];
    FILE* f;
    int i, n = portPsndSfxCount();
    sQuietRead = 1;
    snprintf(path, sizeof(path), "%s/%s", portPracticeUserDir(), LEVELS_FILE);
    f = portFopen(path, "r");
    if (f != NULL) { /* "NAME dB" */
        while (fgets(line, sizeof(line), f) != NULL) {
            char nm[96];
            float db;
            if (sscanf(line, "%95s %f", nm, &db) != 2) {
                continue;
            }
            for (i = 0; i < n && i < LIST; i++) {
                const char* sn = portPsndSfxName(i);
                if (sn != NULL && strcmp(sn, nm) == 0 && !gameSilent(i)) { /* (one learned from another voice) */
                    const float m = powf(10.f, db / 20.f);
                    sMatch[i] = m < MATCH_MIN ? MATCH_MIN : m > MATCH_MAX ? MATCH_MAX : m;
                }
            }
        }
        fclose(f);
    }
    quietPath(path, sizeof(path));
    f = portFopen(path, "r");
    if (f == NULL) {
        return;
    }
    while (fgets(line, sizeof(line), f) != NULL) {
        line[strcspn(line, "\r\n")] = '\0';
        for (i = 0; i < n && i < LIST && line[0] != '\0'; i++) {
            const char* nm = portPsndSfxName(i);
            if (nm != NULL && strcmp(nm, line) == 0 && !gameSilent(i)) { /* (a misjudged one: its remake's plays) */
                sQuiet[i] = 1;
            }
        }
    }
    fclose(f);
}

/* (both by the writer thread, port/bg_write.h: a sound's first play is on the game thread, often a room's first
 * frames, and a file's open and close there held them) */
static void levelAdd(const char* name, float db) {
    char path[1200], line[256];
    snprintf(path, sizeof(path), "%s/%s", portPracticeUserDir(), LEVELS_FILE);
    snprintf(line, sizeof(line), "%s %.2f\n", name, db);
    portBgAppend(path, line, strlen(line));
}

static void quietAdd(const char* name) {
    char path[1200], line[256];
    quietPath(path, sizeof(path));
    snprintf(line, sizeof(line), "%s\n", name);
    portBgAppend(path, line, strlen(line));
}
static const char* sStepName[LIST];
static char sFloor[32]; /* the material of Mario's last step, "" none yet */
static int* sOn;
static int* sVol[3];
static int* sMute[3];
static int sLogAll = -1;

static FILE* openRel(const char* rel, void* user) {
    char path[1200];
    (void)user;
    return portRemakeFolderFile(rel, path, sizeof(path)) ? portRemakeOpenRead(path) : NULL;
}

static void declare(void) {
    if (__atomic_load_n(&sOn, __ATOMIC_ACQUIRE) == NULL) {
        sVol[PORT_MIX_SFX] = portSettingsDeclare("sfx_volume", 100, 0, 100);
        sVol[PORT_MIX_AMBIENCE] = portSettingsDeclare("ambience_volume", 100, 0, 100);
        sMute[PORT_MIX_SFX] = portSettingsDeclare("sfx_mute", 0, 0, 1);
        sMute[PORT_MIX_AMBIENCE] = portSettingsDeclare("ambience_mute", 0, 0, 1);
        __atomic_store_n(&sOn, portSettingsDeclare("remake_sfx_on", 1, 0, 1), __ATOMIC_RELEASE);
    }
}

/* a sound's level as the game's are measured, all its layers together (refOf), by its row and mode */
typedef struct Ref {
    int key; /* (row * 2 + mode + 1; 0 free) */
    float loud, peak, rms;
    float back; /* the rows turn most sounds well down (a footstep to a tenth): what brings this one back to its loudest
                   layer's own level, where its one wave stood, so the match's limits and a sound the game itself plays
                   silent (Mario's jump) stay as they were */
} Ref;
static Ref sRefs[512];
static int armedOn(const Wave* w);
static void disarmAll(void);
static int logAll(void);

static void dropAll(void) {
    int i;
    size_t kept = 0;
    LOCK();
    disarmAll();
    sArchiveGen++;
    for (i = 0; i < (int)(sizeof(sWaves) / sizeof(sWaves[0])); i++) {
        if (sWaves[i].pcm != NULL) {
            if (sWaves[i].users == 0) {
                free(sWaves[i].pcm);
                sWaves[i].pcm = NULL;
                sWaves[i].sound = -1;
            } else {
                kept += (size_t)sWaves[i].frames * 4u;
            }
        }
    }
    sCacheBytes = kept;
    UNLOCK();
    for (i = 0; i < LIST; i++) {
        sPick[i] = -2;
        sTop[i] = -2;
    }
    memset(sRefs, 0, sizeof(sRefs));
    memset(sLogged, 0, sizeof(sLogged));
    memset(sPitchKnown, 0, sizeof(sPitchKnown));
    memset(sStep, 0, sizeof(sStep));
    memset(sQuiet, 0, sizeof(sQuiet));
    memset(sMatch, 0, sizeof(sMatch));
    sQuietRead = 0;
    sFloor[0] = '\0';
    sLastBlip[0] = '\0';
    sLastBlipPick = -1;
    sPickReady = 1;
}

/* ---- Telling the player why the remake's sounds don't all play (once per run each; on frames no menu covers) ---- */

enum { TELL_NONE, TELL_MISMATCH, TELL_MISSING, TELL_COUNT };
#define TELL_FRAMES 360 /* 6 s */
static int sTellWhat, sTellFrames;
static unsigned char sTold[TELL_COUNT];

static void tell(int what) {
    if (!sTold[what]) {
        sTold[what] = 1;
        sTellWhat = what;
        sTellFrames = TELL_FRAMES;
    }
}

static void tellFrame(void) {
    static const char* const kTell[TELL_COUNT][2] = {
        {"", ""},
        {"The remake's sound files don't match, so the game's sounds play.", "Extract the remake again."},
        {"Some of the remake's sound files are missing.", "Extract the remake again."},
    };
    if (sTellFrames <= 0 || sTellWhat <= TELL_NONE || sTellWhat >= TELL_COUNT || portMenuOpen() ||
        (seqGetSeq() != SEQ_GAME && seqGetSeq() != SEQ_BATTLE)) {
        return; /* (in play, not over a menu: the archive is opened at the first sound, the logos', so it waits) */
    }
    sTellFrames--;
    portUiPostNotice("remake_sfx_why", PORT_UI_AT_TOP, PORT_UI_ENGLISH | PORT_UI_SOUND, kTell[sTellWhat][0]);
    portUiPostNotice("remake_sfx_why2", PORT_UI_AT_TOP, PORT_UI_ENGLISH, kTell[sTellWhat][1]);
}

/* the archive of the folder linked now (opened again when another folder is picked) */
static NxSar* archive(void) {
    const char* folder = portRemakeMusicFolder();
    char why[160];
    if (sSarTried && strcmp(folder, sSarFolder) == 0) {
        return sSar;
    }
    portNxSarClose(sSar);
    sSar = NULL;
    snprintf(sSarFolder, sizeof(sSarFolder), "%s", folder);
    sSarTried = 1;
    dropAll();
    if (folder[0] == '\0') {
        return NULL;
    }
    if (!rtRemakeSoundReadable()) {
        printf("[remake sfx] no sound archive: %s (the game's sounds play)\n", rtRemakeVersionMessage());
        portLogFlushSoon();
        return NULL;
    }
    sSar = portNxSarOpen(openRel, NULL, why, sizeof(why));
    if (sSar == NULL) {
        printf("[remake sfx] no sound archive: %s (the game's sounds play)\n", why);
    } else {
        int groups, missing, bad;
        printf("[remake sfx] sound archive: %d sounds\n", portNxSarCount(sSar));
        /* the archive and its group files agreeing: a folder mixing two dumps' files, or a group file cut short,
           would play noise where the remake's waves are; the game's own sounds play instead, and it's said */
        if (!portNxSarCheck(sSar, &groups, &missing, &bad, why, sizeof(why))) {
            printf("[remake sfx] the sound archive and its wave files don't agree: %s; the game's sounds play "
                   "(said on screen)\n",
                   why);
            portNxSarClose(sSar);
            sSar = NULL;
            tell(TELL_MISMATCH);
        } else {
            /* (a whole dump lacks two the archive names: said only when half are gone,
               a copy that left the folder out or whose names' case changed on a case-sensitive disk) */
            const int many = missing * 2 >= groups && missing > 0;
            printf("[remake sfx] sound archive check: %d group files, %d missing%s\n", groups, missing,
                   missing == 0 ? "" : many ? " (their sounds stay the game's; said on screen)"
                                            : " (their sounds stay the game's)");
            if (many) {
                tell(TELL_MISSING);
            }
        }
    }
    portLogFlushSoon();
    return sSar;
}

/* the archive's sound for a remake sound name: the name itself, else the sound its voice plays under another name
   (remake_sound_tables.h rsVoiceSound, followed through voices that name voices); -1 none. *via (may be NULL) gets
   the archive's name when it came through a voice, else NULL */
static int findSound(const char* name, const char** via) {
    int pick = portNxSarFind(sSar, name), hops;
    if (via != NULL) {
        *via = NULL;
    }
    for (hops = 0; pick < 0 && name != NULL && hops < 8 && rvDataLoad(); hops++) {
        if ((name = rsVoiceSound(name)) != NULL && (pick = portNxSarFind(sSar, name)) >= 0 && via != NULL) {
            *via = name;
        }
    }
    return pick;
}

static int chosen(void) {
    const char* e = getenv("TTYD_REMAKE_SFX");
    declare();
    if (e != NULL && e[0] != '\0') {
        return e[0] == '1';
    }
    return *sOn != 0 && portLabOn("remake_music");
}

int portRemakeSfxWanted(void) {
    return chosen() && portRemakeMusicFolder()[0] != '\0';
}

int portRemakeSfxActive(void) {
    if (!sPickReady) {
        dropAll();
    }
    return chosen() && !portRemakeLookHeld() && archive() != NULL;
}

/* a wave's source: the archive's BFWAV, or a recorded stream's file */
static unsigned readSource(NxAudio* a, void* stream, short* pcm, unsigned frames) {
    unsigned got = 0;
    if (a != NULL) {
        return (unsigned)portNxAudioRead(a, pcm, (int)frames);
    }
    while (got < frames) {
        int n = portRemakeMusicStreamRead(stream, pcm + (size_t)got * 2u, (int)(frames - got));
        if (n <= 0) {
            break;
        }
        got += (unsigned)n;
    }
    return got;
}

static void closeSource(NxAudio* a, void* stream) {
    if (a != NULL) {
        portNxAudioClose(a);
    }
    if (stream != NULL) {
        portRemakeMusicStreamClose(stream);
    }
}

static const char* logKey(const char* name, char out[20]);

static void put32(unsigned char* p, unsigned v) {
    p[0] = (unsigned char)v, p[1] = (unsigned char)(v >> 8), p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}

/* Tests ($TTYD_REMAKE_SFX_DUMP=<folder>): each wave as it is cached (at the mixer's rate, before the slot's gains),
   written once as <its key>.wav, so the audio oracle can look for the remake's own sound in the mix where the game
   played it. Nothing of it is kept anywhere else */
static void waveMeasure(Wave* w);
static void waveDump(int sound, const short* pcm, unsigned frames, int rate) {
    static int sDumpOn = -1;
    static char sDir[512];
    char key[20], path[700];
    unsigned char h[44];
    FILE* f;
    if (sDumpOn < 0) {
        const char* e = getenv("TTYD_REMAKE_SFX_DUMP");
        sDumpOn = e != NULL && e[0] != '\0';
        if (sDumpOn) {
            snprintf(sDir, sizeof(sDir), "%s", e);
        }
    }
    if (!sDumpOn || pcm == NULL || rate <= 0) {
        return;
    }
    snprintf(path, sizeof(path), "%s/%s.wav", sDir, logKey(portNxSarName(sSar, sound), key));
    f = fopen(path, "rb");
    if (f != NULL) {
        fclose(f);
        return; /* (once) */
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        return;
    }
    /* (PCM, 2 channels, 16 bits, little-endian: the PC's own) */
    memcpy(h, "RIFF", 4);
    put32(h + 4, 36 + frames * 4u);
    memcpy(h + 8, "WAVEfmt ", 8);
    put32(h + 16, 16);
    h[20] = 1, h[21] = 0, h[22] = 2, h[23] = 0;
    put32(h + 24, (unsigned)rate);
    put32(h + 28, (unsigned)rate * 4u);
    h[32] = 4, h[33] = 0, h[34] = 16, h[35] = 0;
    memcpy(h + 36, "data", 4);
    put32(h + 40, frames * 4u);
    fwrite(h, 1, sizeof(h), f);
    fwrite(pcm, 4, frames, f);
    fclose(f);
}

/* a cached wave of the archive's sound (decoded whole, stereo, at its own rate); NULL with why */
/* a remake sound's pitch, by the voice name asked for (via: the one it plays, when the archive has another) */
typedef RsVoice Pitch; /* (and its filters) */
static Pitch sPickPitch[LIST];

static Pitch pitchOf(const char* name, const char* via) {
    Pitch p;
    if (!rsVoiceOf(name, &p) && via != NULL) {
        rsVoiceOf(via, &p);
    }
    return p;
}

/* (the random part: a sequence of our own, never the game's random numbers) */
static float pitchDraw(float low, float high) {
    static unsigned sSeed = 0x2545F491u;
    sSeed ^= sSeed << 13;
    sSeed ^= sSeed >> 17;
    sSeed ^= sSeed << 5;
    return low + (high - low) * ((float)(sSeed & 0xFFFFu) / 65535.0f);
}

/* --- A voice's filters, put on its wave once as it's cached: a voice that has none, and the mixer, do nothing more ---
   (a random pitch then moves the cutoff with it, by a few percent) */

/* An amount (0 to 1, the player's own files') to the filter it asks for. The curves and widths are our own round
   numbers, not the remake's: smooth ones, held to the audio checks (rsfx_voice_filter). */

/* low-pass amount to cutoff (Hz), 0 none: an octave down each tenth, a touch of it left out, never under 80 Hz */
static double lowPassHz(float amount) {
    const double hz = 25600.0 * pow(2.0, -10.0 * amount);
    return amount <= 0.1f ? 0.0 : hz < 80.0 ? 80.0 : hz;
}

/* high-pass amount to its frequency (Hz): about six octaves over the whole range */
static double highPassHz(float amount) {
    return 145.0 * pow(2.0, 6.2 * amount);
}

/* the band-pass: one wide band, whatever the amount */
#define BAND_LOW_HZ 50.0
#define BAND_HIGH_HZ 10000.0

typedef struct Biquad {
    double b0, b1, b2, a1, a2;
} Biquad;

/* kind 0 the one-pole low-pass, 1 the high-pass, 2 the band-pass */
static Biquad biquad(int kind, double hz, double q, double rate) {
    Biquad c = {0};
    const double w = 6.283185307179586 * hz / rate, cs = cos(w), al = sin(w) / (2.0 * q);
    if (kind == 0) {
        const double k = 2.0 - cs, p = k - sqrt(k * k - 1.0);
        c.b0 = 1.0 - p;
        c.a1 = -p;
        return c;
    }
    c.b0 = kind == 1 ? (1.0 + cs) / 2.0 : al;
    c.b1 = kind == 1 ? -(1.0 + cs) : 0.0;
    c.b2 = kind == 1 ? c.b0 : -al;
    c.a1 = -2.0 * cs;
    c.a2 = 1.0 - al;
    c.b0 /= 1.0 + al;
    c.b1 /= 1.0 + al;
    c.b2 /= 1.0 + al;
    c.a1 /= 1.0 + al;
    c.a2 /= 1.0 + al;
    return c;
}

/* pcm (stereo) through the voice's filters; a loop goes round twice, so its end runs on into its start */
static void waveFilter(short* pcm, unsigned frames, unsigned loopStart, unsigned loopEnd, double rate, const Pitch* v) {
    Biquad f[3];
    int n = 0, i, side;
    const double low = lowPassHz(v->muffle);
    const char* off = getenv("TTYD_REMAKE_SFX_FILTER"); /* (tests: 0 leaves the waves as they are) */
    float* loop = NULL;
    if (off != NULL && off[0] == '0') {
        return;
    }
    if (low > 0.0 && low < rate * 0.49) {
        f[n++] = biquad(0, low, 1.0, rate);
    }
    if (v->highPass > 0.f && highPassHz(v->highPass) < rate * 0.49) {
        f[n++] = biquad(1, highPassHz(v->highPass), 0.85, rate);
    }
    if (v->bandPass > 0.f) {
        const double centre = sqrt(BAND_LOW_HZ * BAND_HIGH_HZ);
        f[n++] = biquad(2, centre, centre / (BAND_HIGH_HZ - BAND_LOW_HZ), rate);
    }
    if (n == 0) {
        return;
    }
    if (loopEnd > loopStart && loopEnd <= frames) {
        loop = (float*)malloc(sizeof(float) * (loopEnd - loopStart));
    }
    for (side = 0; side < 2; side++) {
        double z[3][2] = {{0}};
        unsigned p, turn;
        for (p = loopStart; loop != NULL && p < loopEnd; p++) {
            loop[p - loopStart] = pcm[p * 2 + side];
        }
        for (turn = 0; turn < (loop != NULL ? 2u : 1u); turn++) {
            for (p = turn ? loopStart : 0; p < (loop != NULL ? loopEnd : frames); p++) {
                double x = turn ? loop[p - loopStart] : pcm[p * 2 + side];
                for (i = 0; i < n; i++) {
                    const double y = f[i].b0 * x + z[i][0];
                    z[i][0] = f[i].b1 * x - f[i].a1 * y + z[i][1];
                    z[i][1] = f[i].b2 * x - f[i].a2 * y;
                    x = y;
                }
                pcm[p * 2 + side] = (short)(x > 32767.0 ? 32767 : x < -32768.0 ? -32768 : (int)floor(x + 0.5));
            }
        }
    }
    free(loop);
}

static Wave* waveFor(int sound, const Pitch* v, char* why, size_t whySize) {
    const float octave = v->base;
    int i, free_ = -1, oldest = -1;
    size_t size = 0;
    unsigned char* data;
    NxSarSound info;
    NxAudioInfo ai;
    NxAudio* a;
    void* stream = NULL;
    Wave* w;
    for (i = 0; i < (int)(sizeof(sWaves) / sizeof(sWaves[0])); i++) {
        if (sWaves[i].pcm != NULL && sWaves[i].gen == sArchiveGen && sWaves[i].sound == sound &&
            sWaves[i].octave == octave && sWaves[i].filter[0] == v->muffle && sWaves[i].filter[1] == v->highPass &&
            sWaves[i].filter[2] == v->bandPass) {
            sWaves[i].lastUse = ++sClock;
            return &sWaves[i];
        }
    }
    data = portNxSarLoadWave(sSar, sound, &size, &info, why, whySize);
    if (data == NULL) {
        /* a recorded stream (the cutscenes'): its own file, read by the remake music's reader */
        char rel[200], path[1200];
        PortRemakeStreamInfo si;
        void* st;
        if (!portNxSarSound(sSar, sound, &info) || info.kind != NX_SAR_STREAM) {
            return NULL;
        }
        snprintf(rel, sizeof(rel), "sound/stream/%s_opus_f.opus", portNxSarName(sSar, sound));
        if (!portRemakeFolderFile(rel, path, sizeof(path))) {
            snprintf(why, whySize, "%s isn't in the folder", rel);
            return NULL;
        }
        st = portRemakeMusicStreamOpen(path, &si, why, whySize);
        if (st == NULL) {
            return NULL;
        }
        if (si.length == 0 || si.length > MAX_FRAMES) {
            portRemakeMusicStreamClose(st);
            snprintf(why, whySize, "its stream is %u frames long", si.length);
            return NULL;
        }
        info.pitch = 1.0f;
        ai.length = si.length;
        ai.rate = si.rate;
        ai.hasLoop = si.loopEnd != 0;
        ai.loopStart = si.loopStart;
        ai.loopEnd = si.loopEnd;
        a = NULL;
        stream = st;
    } else {
        a = portNxAudioOpenMem(data, size, &ai, why, whySize); /* (data is its own from here) */
        if (a == NULL) {
            return NULL;
        }
        if (ai.length == 0 || ai.length > MAX_FRAMES) {
            portNxAudioClose(a);
            snprintf(why, whySize, "its wave is %u frames long", ai.length);
            return NULL;
        }
    }
    info.pitch *= exp2f(octave);
    LOCK();
    /* a free place, or the least used one nobody plays (and room in the cache) */
    for (i = 0; i < (int)(sizeof(sWaves) / sizeof(sWaves[0])); i++) {
        if (sWaves[i].pcm == NULL) {
            if (free_ < 0) {
                free_ = i;
            }
        } else if (sWaves[i].users == 0 && !armedOn(&sWaves[i]) &&
                   (oldest < 0 || sWaves[i].lastUse < sWaves[oldest].lastUse)) {
            oldest = i;
        }
    }
    while ((free_ < 0 || sCacheBytes + ai.length * 4u > CACHE_BYTES) && oldest >= 0) {
        sCacheBytes -= sWaves[oldest].frames * 4u;
        free(sWaves[oldest].pcm);
        sWaves[oldest].pcm = NULL;
        sWaves[oldest].sound = -1;
        if (free_ < 0) {
            free_ = oldest;
        }
        oldest = -1;
        for (i = 0; i < (int)(sizeof(sWaves) / sizeof(sWaves[0])); i++) {
            if (sWaves[i].pcm != NULL && sWaves[i].users == 0 && !armedOn(&sWaves[i]) &&
                (oldest < 0 || sWaves[i].lastUse < sWaves[oldest].lastUse)) {
                oldest = i;
            }
        }
    }
    UNLOCK();
    if (free_ < 0) {
        closeSource(a, stream);
        snprintf(why, whySize, "every cached wave is playing");
        return NULL;
    }
    w = &sWaves[free_];
    {
        short* pcm = malloc((size_t)ai.length * 4u);
        if (pcm == NULL) {
            closeSource(a, stream);
            snprintf(why, whySize, "out of memory");
            return NULL;
        }
        const int tables = rvDataLoad();
        const unsigned duck = tables ? portRemakeDuckKindsFor(portNxSarName(sSar, sound)) : 0u;
        const float sendA = tables ? portRemakeReverbSend(portNxSarName(sSar, sound), 0) : 0.f;
        const float sendB = tables ? portRemakeReverbSend(portNxSarName(sSar, sound), 1) : 0.f;
        ai.length = readSource(a, stream, pcm, ai.length);
        closeSource(a, stream);
        {
            /* at the mixer's rate once, as it's cached (port/audio_mix.h): the voices then step through it a frame
               at a time, with nothing folded back */
            const unsigned le = ai.hasLoop ? (ai.loopEnd < ai.length ? ai.loopEnd : ai.length) : 0;
            const unsigned ls = ai.hasLoop && ai.loopStart < le ? ai.loopStart : 0;
            unsigned m, ls2, le2;
            float lin;
            short* at = portResampleWave(pcm, ai.length, ls, le, (double)ai.rate * info.pitch / RATE, &m, &ls2, &le2,
                                         logAll() ? &lin : NULL);
            if (at != NULL) {
                if (logAll()) {
                    printf("[remake sfx] %s: %d Hz x %.3f to %d (a straight line: %.1f dB off)\n",
                           portNxSarName(sSar, sound), ai.rate, info.pitch, RATE, lin);
                    portLogFlushSoon();
                }
                free(pcm);
                pcm = at;
                ai.length = m;
                ai.hasLoop = le != 0;
                ai.loopStart = ls2;
                ai.loopEnd = le2;
                ai.rate = RATE;
                info.pitch = 1.0f;
            }
        }
        waveFilter(pcm, ai.length, ai.hasLoop ? ai.loopStart : 0, ai.hasLoop ? ai.loopEnd : 0,
                   (double)ai.rate * info.pitch, v);
        LOCK();
        w->duck = duck;
        sDuckStale |= !tables;
        w->send[0] = sendA;
        w->send[1] = sendB;
        w->pcm = pcm;
        w->sound = sound;
        w->octave = octave;
        w->filter[0] = v->muffle;
        w->filter[1] = v->highPass;
        w->filter[2] = v->bandPass;
        w->gen = sArchiveGen;
        w->frames = ai.length;
        w->loopStart = ai.hasLoop ? ai.loopStart : 0;
        w->loopEnd = ai.hasLoop ? (ai.loopEnd < ai.length ? ai.loopEnd : ai.length) : 0;
        w->rate = ai.rate;
        w->gain = (float)info.volume / 127.0f;
        w->pitch = info.pitch;
        w->users = 0;
        w->lastUse = ++sClock;
        sCacheBytes += (size_t)ai.length * 4u;
        UNLOCK();
        waveDump(sound, pcm, ai.length, ai.rate);
        waveMeasure(w);
    }
    return w;
}

/* ---- Slots and voices ---- */

/* a wave's loudest sample and its RMS over PARITY_MS from its first heard sample (the louder side each frame, its loop
   followed), as the mixer measures a voice (waveChunkEnergy), on the wave as a whole */
static void waveMeasure(Wave* w) {
    const unsigned window = (unsigned)(PARITY_MS * (double)w->rate * w->pitch / 1000.0); /* (its frames played in it) */
    unsigned p, k, from = 0;
    double e = 0.0;
    int pk = 0;
    if (w->pcm == NULL || w->frames == 0) {
        return;
    }
    for (p = 0; p < w->frames * 2u; p++) {
        const int a = w->pcm[p] < 0 ? -w->pcm[p] : w->pcm[p];
        pk = a > pk ? a : pk;
    }
    while (from < w->frames) {
        const double a = w->pcm[from * 2], b = w->pcm[from * 2 + 1];
        if ((a * a > b * b ? a * a : b * b) >= 4.0 / ((double)LEVEL * LEVEL)) {
            break;
        }
        from++;
    }
    for (k = 0, p = from; k < window && p < w->frames; k++, p++) {
        double a, b;
        if (w->loopEnd != 0 && p >= w->loopEnd) {
            p = w->loopStart;
        }
        a = w->pcm[p * 2];
        b = w->pcm[p * 2 + 1];
        e += a * a > b * b ? a * a : b * b;
    }
    w->peakAll = (float)pk;
    w->rmsHead = (float)sqrt(e / window);
    w->loud = portSfxLevelOf(w->pcm, w->frames, w->loopStart, w->loopEnd, (double)w->rate * w->pitch);
}

typedef struct Slot {
    unsigned serial;
    Wave* wave;  /* armed: the remake's wave for its sound */
    int layers;  /* its layers (wave is the first's), each with its place in play.layer's id */
    Wave* waves[RSP_LAYERS];
    RspPlay play;    /* its layers' delays, volumes and the rest; top -1: its one wave as it is */
    float loud, refPeak, refRms; /* its level at full volume, its layers together (waveMeasure's three) */
    int silent;  /* armed with nothing: a later part of a scene the remake plays as one sound (kSceneSounds) */
    int keep;    /* a scene's one sound: the game stopping its own part doesn't cut it (kSceneSounds) */
    int cat;     /* PORT_MIX_SFX or PORT_MIX_AMBIENCE */
    int started;
    int vol, pan;
    int live;    /* seen this frame (2), then 1 */
    int index;   /* its sound's list index, -1 none (for the check against the game's) */
    float peak;  /* the loudest its remake voices have been (the mixer's, before the sliders) */
    float peakAll; /* the loudest its remake voices' waves get anywhere (the same scale) */
    float rmsHead; /* their waves' RMS over PARITY_MS from first heard (the same scale), the louder voice's */
    float loudAll; /* their waves' loudest SFX_LEVELS_WINDOW_MS (the same scale): a swell's level, where its head is
                      quiet */
    double energy; /* their sum of squares over the first PARITY_MS after first heard (as the game's) */
    int heardAt;   /* the mixer's frame it was first heard, -1 not yet */
    float match;   /* the gain that brings its remake sound to the game's loudness (1: as it is) */
    int learned;   /* match is its sound's learned one (else it follows the game's as both play) */
    int measured;  /* match is from the game's sound measured at the start (sfx_levels.h; learned is set too) */
    int entryVol;  /* its game sound's entry volume (0: the game's is silent, the remake's plays at its own) */
} Slot;

typedef struct Voice {
    Wave* wave;  /* NULL free */
    int owner;   /* its slot, -1 let finish */
    unsigned serial;
    double pos;  /* frames into the wave */
    double step;
    int vol, pan, cat;
    int fade;    /* frames left of a stop's fade, 0 none */
    unsigned born; /* (its start, for the oldest of one wave) */
    float match;   /* its slot's match, kept once the slot lets it finish */
    /* a looping wave whose game sound ended by itself (not stopped): it goes on for LINGER_FRAMES at its level, and
       when the game starts the same sound again in that time (an ambience part the game plays back to back, ENV
       types 1 and 3: its one-shot over, the next at once) the new slot takes this voice on where it is, instead of
       the remake's loop starting from its top each time the game's part ends; else it fades then */
    int linger;    /* game frames left (0: none) */
    int index;     /* the sound list index its slot played (-1 none) */
    /* its layer (RspLayer), and where it is in it */
    RspLayer l;
    unsigned play;  /* its sound's number (every layer the same) */
    double startMs; /* on nowMs's clock */
    int wait;       /* mixer frames before it starts; HELD: when the stage before it has ended */
    unsigned age;   /* mixer frames it has played */
    int fadeOf;     /* the fade's whole length */
    float env;      /* its envelopes' level (kept while it fades) */
    float shape;    /* the last block's gain: envelopes, swings, its group, the field or battle volume */
    int shaped;     /* (shape is set) */
    double bend;    /* its pitch swing now, as a factor */
    struct {
        float at, step;
        int left;
    } swing[2];     /* (volume, pitch) */
    float thin;     /* a low-pass over its own: played close on the last one */
    int held;       /* a menu came up over it: it waits where it is (portRemakeSndEnvHeldGain) */
    int low;        /* the filter below runs (1: from the next frame on) */
    float x1[2], y1[2];
} Voice;
#define HELD (-1)
#define BLOCK 32 /* (1 ms: how often a voice's shape moves, straight lines between) */
#define LINGER_FRAMES 3

static Slot sSlot[SLOTS + OWN_SLOTS];
static Voice sVoice[VOICES];
static unsigned sBorn;
static unsigned sPlayNo;
static int sBattle; /* 1 in a battle: the rows' battle volume, else their field volume */
#define GROUPS 96
static float sGroup[GROUPS][2]; /* each group's volume and low-pass (a frame's, under the lock) */
static int sHouseGroup[2] = {-2, -2}; /* the ambience groups of a house's inside, of the street: -1 none, -2 not looked up */
static Wave* sLoading[RSP_LAYERS * 2]; /* (being gathered for one sound: not let go from the cache) */
static int sLoadingN;
/* the sounds playing that turn others down */
static unsigned sEvents[64];

/* (under the lock) a slot armed with w: it isn't let go from the cache */
static int armedOn(const Wave* w) {
    int i;
    for (i = 0; i < SLOTS + OWN_SLOTS; i++) {
        int k;
        for (k = 0; sSlot[i].wave != NULL && k < sSlot[i].layers; k++) {
            if (sSlot[i].waves[k] == w) {
                return 1;
            }
        }
    }
    for (i = 0; i < sLoadingN; i++) {
        if (sLoading[i] == w) {
            return 1;
        }
    }
    return 0;
}

static void releaseSlot(int slot, int stop);
/* (under the lock) every slot let go: the folder changed */
static void disarmAll(void) {
    int i;
    sHouseGroup[0] = sHouseGroup[1] = -2;
    for (i = 0; i < SLOTS; i++) {
        sSlot[i].wave = NULL;
        sSlot[i].silent = 0;
        sSlot[i].keep = 0;
    }
    for (; i < SLOTS + OWN_SLOTS; i++) {
        releaseSlot(i, 1);
        sSlot[i].wave = NULL;
    }
}

/* ---- Scenes the remake plays as one sound ----
   Where the game plays a scene as several short sounds one after another and the remake plays one sound over the
   whole scene, the scene's first call plays the remake's sound and its later parts play nothing (pairing each part
   would lay the scene's sound over itself once per call). A row: the room ("" any), the game's sound, the remake's
   ("-": nothing), and for a sound the game repeats under one name, how many frames after its previous call a call
   still belongs to the same scene (silent; 0: every call of it is the scene's start), and whether the remake's sound
   plays out when the game stops its own part early (keep: the game's part is a loop it stops partway through the
   scene). Our own matches of the game's scripts to scenes: Merlon's spell (tik_12: 7 parts), Merlee's (npcdrv's
   field and battle spell: 5 parts), the paper boat's fold (mot_ship: 4 calls 12 frames apart), the quiz statues'
   paper folds (hei_07 and aji_04: offscreen_to_quiz's 16 PUZZLE1 ticks, at most 666 ms apart, are the quiz's
   start; offscreen_to_normal's MOVE1 + PUZZLE2 steps, at most 666 ms apart, its end), a house front's flaps
   (evt_door's shop shutters and every house's evtWall panels: HOUSE_DOWN1 always plays beside house_open_se's
   HOUSE_OPEN1, whose pair is the whole fold), the Thousand-Year Door's monument crumbling (hei_00 evt_snd: 20
   cracks, at most 233 ms apart), the iron shutter (dou_05: the game's SLIDE_DOOR1_UP loop, stopped after 2 s, then
   its DOWN thud) and Bowser's dive into the sea (muj_20 muj_20_koopa_evt: the game's KUPPA_AIRSHIP_FALL1, stopped
   at the water, then DOWN_SEA1). The remake's sounds are keys (port/remake_names.h). */
static const struct {
    const char* room;
    const char* gc;
    const char* remake;
    int repeatFrames;
    int keep;
} kSceneSounds[] = {
    {"tik_12", "SFX_EVT_INCANT_CUBE1", "#hb083ca7ab7794a98", 0},
    {"tik_12", "SFX_EVT_INCANT_CUBE2", "-", 0},
    {"tik_12", "SFX_EVT_INCANT_CUBE3", "-", 0},
    {"tik_12", "SFX_EVT_INCANT_CUBE4", "-", 0},
    {"tik_12", "SFX_EVT_INCANT_CUBE4_2", "-", 0},
    {"tik_12", "SFX_EVT_INCANT_CUBE5", "-", 0},
    {"tik_12", "SFX_EVT_INCANT_CUBE7", "-", 0},
    {"", "SFX_EVT_FLD_INCANT_CUBE1", "#hde85e2abf46696e7", 0},
    {"", "SFX_EVT_FLD_INCANT_CUBE2", "-", 0},
    {"", "SFX_EVT_FLD_INCANT_CUBE3", "-", 0},
    {"", "SFX_EVT_FLD_INCANT_CUBE4", "-", 0},
    {"", "SFX_EVT_FLD_INCANT_CUBE5", "-", 0},
    {"", "SFX_EVT_BTL_INCANT_CUBE1", "#hde85e2abf46696e7", 0},
    {"", "SFX_EVT_BTL_INCANT_CUBE2", "-", 0},
    {"", "SFX_EVT_BTL_INCANT_CUBE3", "-", 0},
    {"", "SFX_EVT_BTL_INCANT_CUBE4", "-", 0},
    {"", "SFX_EVT_BTL_INCANT_CUBE5", "-", 0},
    {"", "SFX_MARIO_SHIP1_1", "#ha2bbeda75c0bf3d6", 30},
    {"hei_07", "SFX_OFF1_PUZZLE1", "#hd5f3f6925d5786ac", 60},
    {"aji_04", "SFX_OFF1_PUZZLE1", "#h89faaa203c9678d6", 60},
    {"hei_07", "SFX_OFF1_PUZZLE_MOVE1", "#had69a2d6242e12f5", 60},
    {"aji_04", "SFX_OFF1_PUZZLE_MOVE1", "#he545ecb8df45d353", 60},
    {"hei_07", "SFX_OFF1_PUZZLE2", "-", 0},
    {"aji_04", "SFX_OFF1_PUZZLE2", "-", 0},
    {"", "SFX_HOUSE_DOWN1", "-", 0},
    {"hei_00", "SFX_OFF1_ROCK_BREAK1", "#h2ef7d39b2163d371", 30},
    {"dou_05", "SFX_SLIDE_DOOR1_UP", "#hca9028df6e1f82ae", 0, 1},
    {"dou_05", "SFX_SLIDE_DOOR1_DOWN", "-", 0},
    {"muj_20", "SFX_KUPPA_AIRSHIP_FALL1", "#h64f58e5e286a0efc", 0, 1},
    {"muj_20", "SFX_KUPPA_AIRSHIP_DOWN_SEA1", "-", 0},
};
#define SCENE_ROWS (sizeof(kSceneSounds) / sizeof(kSceneSounds[0]))
static unsigned sFrameNo;              /* (game frames, for the repeats) */
static unsigned sSceneLast[SCENE_ROWS]; /* (each row's last call, frame + 1; 0 none) */

/* the scene's answer for the game's sound name in this room: NULL none, "-" nothing, else the remake's sound (*keep:
   it plays out when the game stops its part) */
static const char* sceneSound(const char* name, int* keep) {
    const char* room = gp != NULL ? gp->currentMapName : "";
    size_t i;
    *keep = 0;
    for (i = 0; i < SCENE_ROWS; i++) {
        if (strcmp(kSceneSounds[i].gc, name) != 0 ||
            (kSceneSounds[i].room[0] != '\0' && strcmp(kSceneSounds[i].room, room) != 0)) {
            continue;
        }
        if (kSceneSounds[i].repeatFrames > 0) {
            const unsigned last = sSceneLast[i];
            sSceneLast[i] = sFrameNo + 1;
            if (last != 0 && sFrameNo + 1 - last <= (unsigned)kSceneSounds[i].repeatFrames) {
                return "-"; /* (the same scene, a later part) */
            }
        }
        *keep = kSceneSounds[i].keep;
        return strcmp(kSceneSounds[i].remake, "-") == 0 ? "-" : rtNameOf(kSceneSounds[i].remake);
    }
    return NULL;
}

/* a remake sound's name as the log gives it: its key (port/remake_names.h; rows match the keys) */
static const char* logKey(const char* name, char out[20]) {
    return name == NULL || rtNameHasKey(name) ? name : rtNameKey(name, out);
}

static int logAll(void) {
    if (sLogAll < 0) {
        const char* e = getenv("TTYD_REMAKE_SFX_LOG");
        sLogAll = e != NULL && e[0] == '1';
    }
    return sLogAll;
}

static void parityCheck(int slot, int index, float peak, double rms, float loud, int learned, float match, int cut);
/* a slot's loudest for the boost's limit: its waves' whole peak (a boost judged on the part played so far clipped
   the louder part after it), else what its voices have played */
static float slotPeak(int slot) {
    return sSlot[slot].peakAll > sSlot[slot].peak ? sSlot[slot].peakAll : sSlot[slot].peak;
}
static void releaseSlot(int slot, int stop);

/* (logged once a sound, or each time with the full log: the audio check's, tools/port/audio_oracle.py) */
static void pitchLog(const char* name, Pitch p) {
    if (logAll() && (p.base != 0.f || p.low != 0.f || p.high != 0.f)) {
        printf("[remake sfx] %s: its voice plays at %+.2f semitones, %+.2f to %+.2f at random\n", name,
               (double)(p.base * 12.f), (double)(p.low * 12.f), (double)(p.high * 12.f));
        portLogFlushSoon();
    }
    if (logAll() && (p.muffle != 0.f || p.highPass != 0.f || p.bandPass != 0.f)) {
        printf("[remake sfx] %s: its voice's filters: low-pass %.0f Hz, high-pass %.0f Hz, band-pass %d (0 none)\n", name,
               lowPassHz(p.muffle), p.highPass > 0.f ? highPassHz(p.highPass) : 0.0, p.bandPass > 0.f);
        portLogFlushSoon();
    }
}

/* ---- The remake's own way of playing a sound (remake_sound_play.h) ---- */

/* tests: TTYD_REMAKE_SND_SEQ=0 each sound its one wave, as before; TTYD_REMAKE_SND_LIMITS=0 no limits, and nothing
   turned down by another sound */
static int switchOn(const char* name, int* state) {
    if (*state == 0) {
        const char* e = getenv(name);
        *state = e != NULL && e[0] == '0' ? -1 : 1;
    }
    return *state > 0;
}
static int seqOn(void) {
    static int s;
    return switchOn("TTYD_REMAKE_SND_SEQ", &s);
}
static int limitsOn(void) {
    static int s;
    return switchOn("TTYD_REMAKE_SND_LIMITS", &s);
}

/* game time, in ms (60 frames a second whatever the screen's rate: portRemakeSfxFrame is the game's frame) */
static double nowMs(void) {
    return sFrameNo * (1000.0 / 60.0);
}

/* the remake's row for a pair's name: the row of that name, the varied sequence it is one of, or for Mario's feet and
   hammer the sequence for the same floor (the pairs name one wave of each: left 1, right 2, landing 3); -1 none */
static int topOf(const char* pair) {
    char name[96];
    size_t n;
    int top;
    if (pair == NULL || !seqOn() || !rvDataLoad() || !rspReady()) {
        return -1;
    }
    n = strlen(pair);
    if (strncmp(pair, "SE_SNK_FS_", 10) == 0 && n > 12 && pair[n - 2] == '_' && pair[n - 1] >= '1' &&
        pair[n - 1] <= '3') {
        static const char* const kFoot[3] = {"FSL", "FSR", "LND"};
        snprintf(name, sizeof(name), "SE_MAR_%s_%.*s", kFoot[pair[n - 1] - '1'], (int)(n - 12), pair + 10);
        if ((top = rspFind(name)) >= 0) {
            return top;
        }
    }
    if (strncmp(pair, "SE_MAR_Hammer_Hit_", 18) == 0 && n < sizeof(name) && pair[n - 1] >= '0' && pair[n - 1] <= '9') {
        snprintf(name, sizeof(name), "%.*s", (int)(n - 1), pair);
        if ((top = rspFind(name)) >= 0) {
            return top;
        }
    }
    if ((top = rspFind(pair)) >= 0) {
        return top;
    }
    return rspVariedOf(pair);
}

/* the waves of p's layers; a layer the archive has no wave for is left out. How many there are */
static int gather(RspPlay* p, Wave* waves[RSP_LAYERS]) {
    char why[160];
    int i, n = 0;
    for (i = 0; i < p->layers; i++) {
        RspLayer l = p->layer[i];
        const Pitch v = {l.pitch, 0.f, 0.f, l.muffle, l.highPass, l.bandPass};
        const int sound = portNxSarFind(sSar, l.wave);
        Wave* w;
        why[0] = '\0';
        w = sound >= 0 ? waveFor(sound, &v, why, sizeof(why)) : NULL;
        if (w == NULL) {
            static int sSaid;
            char k[20];
            if (sSaid < 20) {
                sSaid++;
                printf("[remake sfx] a layer left out: %s %s\n", logKey(l.wave, k), sound < 0 ? "isn't in the archive" : why);
                portLogFlushSoon();
            }
            continue;
        }
        LOCK();
        if (sLoadingN < (int)(sizeof(sLoading) / sizeof(sLoading[0]))) {
            sLoading[sLoadingN++] = w;
        }
        UNLOCK();
        l.id = n;
        waves[n] = w;
        p->layer[n++] = l;
    }
    p->layers = n;
    return n;
}

static void gathered(void) {
    LOCK();
    sLoadingN = 0;
    UNLOCK();
}

static float envelopes(const RspLayer* l, float ms) {
    float v = 1.f;
    int i;
    for (i = 0; i < l->envelopes; i++) {
        const RspEnvelope* e = &l->envelope[i];
        float t = ms + e->age;
        if (t < e->attack) {
            v *= t / e->attack;
            continue;
        }
        t -= e->attack + e->hold;
        v *= t < 0.f ? 1.f : t < e->decay ? 1.f + (e->sustain - 1.f) * t / e->decay : e->sustain;
    }
    return v;
}

/* a sound that its row silences altogether here (its field or battle volume 0) keeps the other's: the pair is ours */
static void modeHeard(RspPlay* p) {
    float most[2] = {0.f, 0.f};
    int i, k;
    for (i = 0; i < p->layers; i++) {
        for (k = 0; k < 2; k++) {
            most[k] = fmaxf(most[k], p->layer[i].mode[k] * p->layer[i].volume);
        }
    }
    for (k = 0; k < 2; k++) {
        for (i = 0; most[k] <= 0.f && i < p->layers; i++) {
            p->layer[i].mode[k] = p->layer[i].mode[1 - k];
        }
    }
}

#define REF_FRAMES (RATE * 8) /* (no sound is louder later than that) */

/* the level of the sound at top, every layer in its place, with nothing left to chance: what it is brought to the
   game's loudness by, so its layers and variants keep their own differences. 0 when there's nothing to measure */
static int refOf(int top, Ref* out) {
    const int key = top * 2 + sBattle + 1;
    Ref* at = &sRefs[(unsigned)key % (sizeof(sRefs) / sizeof(sRefs[0]))];
    Wave* w[RSP_LAYERS];
    RspPlay p;
    float best = 0.f;
    int i, n;
    if (at->key == key) {
        *out = *at;
        return 1;
    }
    rspPlay(top, 1, &p);
    if ((n = gather(&p, w)) == 0) {
        return 0;
    }
    modeHeard(&p);
    memset(out, 0, sizeof(*out));
    out->key = key;
    for (i = 0; i < n; i++) {
        const float v = p.layer[i].volume * p.layer[i].mode[sBattle] * w[i]->gain * w[i]->loud;
        if (v > best) {
            best = v;
            out->back = w[i]->gain * w[i]->loud;
        }
    }
    if (n == 1 && p.layer[0].envelopes == 0) {
        const float g = w[0]->gain * p.layer[0].volume * p.layer[0].mode[sBattle];
        out->loud = g * w[0]->loud;
        out->peak = g * w[0]->peakAll;
        out->rms = g * w[0]->rmsHead;
    } else {
        unsigned frames = 0, k;
        float *sum, peak = 0.f;
        short* pcm;
        for (i = 0; i < n; i++) {
            const unsigned from = (unsigned)(p.layer[i].delay * (RATE / 1000.f));
            const unsigned end = from + (w[i]->loopEnd != 0 ? w[i]->frames + RATE : w[i]->frames);
            frames = end > frames ? end : frames;
        }
        frames = frames > REF_FRAMES ? REF_FRAMES : frames;
        sum = (float*)calloc((size_t)frames * 2u, sizeof(float));
        pcm = (short*)malloc((size_t)frames * 4u);
        if (sum == NULL || pcm == NULL) {
            free(sum);
            free(pcm);
            return 0;
        }
        for (i = 0; i < n; i++) {
            const RspLayer* l = &p.layer[i];
            const unsigned from = (unsigned)(l->delay * (RATE / 1000.f));
            const float g = w[i]->gain * l->volume * l->mode[sBattle];
            unsigned q = (unsigned)(l->start * (RATE / 1000.f));
            for (k = from; k < frames; k++, q++) {
                float e = g;
                if (w[i]->loopEnd != 0 && q >= w[i]->loopEnd) {
                    q = w[i]->loopStart;
                }
                if (q >= w[i]->frames || (l->longest > 0.f && (float)(k - from) > l->longest * (RATE / 1000.f))) {
                    break;
                }
                if (l->envelopes > 0) {
                    e *= envelopes(l, (float)(k - from) * (1000.f / RATE));
                }
                sum[k * 2] += e * w[i]->pcm[q * 2];
                sum[k * 2 + 1] += e * w[i]->pcm[q * 2 + 1];
            }
        }
        for (k = 0; k < frames * 2u; k++) {
            peak = fmaxf(peak, fabsf(sum[k]));
        }
        if (peak > 0.f) {
            Wave t;
            const float scale = 30000.f / peak;
            memset(&t, 0, sizeof(t));
            for (k = 0; k < frames * 2u; k++) {
                pcm[k] = (short)(sum[k] * scale);
            }
            t.pcm = pcm;
            t.frames = frames;
            t.rate = RATE;
            t.pitch = 1.f;
            waveMeasure(&t);
            out->loud = t.loud / scale;
            out->peak = peak;
            out->rms = t.rmsHead / scale;
        }
        free(sum);
        free(pcm);
    }
    if (out->loud <= 0.f || out->back <= 0.f) {
        return 0;
    }
    out->back /= out->loud;
    out->loud *= out->back;
    out->peak *= out->back;
    out->rms *= out->back;
    *at = *out;
    return 1;
}

/* (under the lock) the slot plays its one wave as it is, at its voice's pitch */
static void armOne(Slot* s, Wave* w, const Pitch* p) {
    RspLayer* l = &s->play.layer[0];
    int i;
    memset(&s->play, 0, sizeof(s->play));
    s->play.top = -1;
    s->play.layers = 1;
    l->volume = l->mode[0] = l->mode[1] = 1.f;
    l->pitchRandom = p->low != p->high ? pitchDraw(p->low, p->high) : 0.f;
    l->muffle = p->muffle;
    l->sendA = l->sendB = -1.f;
    l->group = -1;
    l->priority = 64;
    for (i = 0; i < RSP_PATH; i++) {
        l->path[i] = -1;
    }
    s->waves[0] = w;
    s->layers = 1;
    s->loud = w->gain * w->loud;
    s->refPeak = w->gain * w->peakAll;
    s->refRms = w->gain * w->rmsHead;
    s->wave = w;
}

/* the slot plays the remake's row top as the remake does; its level by the row level (its own, or the plain form's of
   one the remake has quieter forms of). The loudest layer's wave, NULL: nothing of it can be read */
static Wave* armTop(int slot, unsigned serial, int top, int level) {
    Slot* s = &sSlot[slot];
    Wave* w[RSP_LAYERS];
    Wave* most = NULL;
    RspPlay p;
    Ref ref;
    float best = -1.f;
    int i;
    if (top < 0) {
        return NULL;
    }
    rspPlay(top, 0, &p);
    if (gather(&p, w) == 0 || !refOf(level, &ref)) {
        gathered();
        return NULL;
    }
    modeHeard(&p);
    for (i = 0; i < p.layers; i++) {
        const float v = p.layer[i].volume * p.layer[i].mode[sBattle] * w[i]->gain * w[i]->loud;
        if (v > best) {
            best = v;
            most = w[i];
        }
    }
    LOCK();
    if (s->serial == serial) {
        memcpy(s->waves, w, sizeof(w));
        s->play = p;
        for (i = 0; i < p.layers; i++) {
            s->play.layer[i].volume *= ref.back;
        }
        s->layers = p.layers;
        s->loud = ref.loud;
        s->refPeak = ref.peak;
        s->refRms = ref.rms;
        s->cat = PORT_MIX_SFX;
        s->wave = w[0];
    }
    sLoadingN = 0;
    UNLOCK();
    if (logAll()) {
        char k[20];
        if (p.dropped > 0 || p.deep) {
            printf("[remake sfx] %s: %d quiet layers left out%s\n", logKey(rspName(top), k), p.dropped,
                   p.deep ? ", and a name inside itself" : "");
        }
        for (i = 0; i < p.layers; i++) {
            const RspLayer* l = &p.layer[i];
            printf("[remake sfx]   slot %d layer %d: %s after %.0f ms, %+.2f dB, %+.2f semitones (%+.2f of it at random), "
                   "group %s, low-pass %.0f Hz, high-pass %.0f Hz, band-pass %d (0 none)\n",
                   slot, i + 1, logKey(l->wave, k), (double)l->delay,
                   20.0 * log10(fmax(1e-5, (double)(l->volume * l->mode[sBattle]))),
                   12.0 * (double)(l->pitch + l->pitchRandom), 12.0 * (double)l->pitchRandom,
                   l->group >= 0 ? rspGroupName(l->group) : "-", lowPassHz(l->muffle),
                   l->highPass > 0.f ? highPassHz(l->highPass) : 0.0, l->bandPass > 0.f);
        }
        portLogFlushSoon();
    }
    return most;
}

/* " (... layers of #key)" for the log, "" for its one wave */
static const char* layersLog(int slot, char* out, size_t size) {
    char k[20];
    const RspPlay* p = &sSlot[slot].play;
    out[0] = '\0';
    if (p->top >= 0) {
        snprintf(out, size, ", %d of %s", p->layers, logKey(rspName(p->top), k));
    }
    return out;
}

void portRemakeSfxArm(int slot, unsigned serial, const char* name, int index) {
    Wave* w = NULL;
    char why[160];
    int pDo = 0, pIndex = -1, pLearned = 0;
    float pPeak = 0.f, pMatch = 1.f;
    double pRms = 0.0;
    float pLoud = 0.f;
    if (slot < 0 || slot >= SLOTS) {
        return;
    }
    LOCK();
    if (sSlot[slot].wave != NULL && sSlot[slot].started) {
        pDo = 1;
        pLoud = sSlot[slot].loudAll;
        pIndex = sSlot[slot].index;
        pPeak = slotPeak(slot);
        pRms = sSlot[slot].rmsHead > 0.f ? sSlot[slot].rmsHead
                                         : sqrt(sSlot[slot].energy / (PARITY_MS * RATE / 1000.0));
        pLearned = sSlot[slot].learned + sSlot[slot].measured; /* (2: measured at the start) */
        pMatch = sSlot[slot].match;
    }
    /* the slot taken again before its last sound's end was seen (the game frees a slot the frame its sound ends and
       may start the next one on it at once): that sound's voices let go as an end would (a one-shot plays out, a
       loop lingers then fades). Kept, a looping one was nobody's to stop: it played on for good, under the next */
    releaseSlot(slot, 0);
    sSlot[slot].index = index >= 0 && index < LIST ? index : -1;
    sSlot[slot].peak = 0.f;
    sSlot[slot].peakAll = 0.f;
    sSlot[slot].rmsHead = 0.f;
    sSlot[slot].loudAll = 0.f;
    sSlot[slot].energy = 0.0;
    sSlot[slot].started = 0;
    sSlot[slot].learned = 0;
    sSlot[slot].match = 1.f;
    UNLOCK();
    if (pDo) {
        parityCheck(slot, pIndex, pPeak, pRms, pLoud, pLearned, pMatch, 1); /* (the sound it had, cut short) */
    }
    salPcTagPeakTake(slot + 1); /* (the game's sound on it starts its measure afresh) */
    salPcTagRmsTake(slot + 1);
    LOCK();
    sSlot[slot].energy = 0.0;
    sSlot[slot].heardAt = -1;
    sSlot[slot].match = index >= 0 && index < LIST && sMatch[index] > 0.f ? sMatch[index] : 1.f;
    sSlot[slot].learned = index >= 0 && index < LIST && sMatch[index] > 0.f;
    sSlot[slot].serial = serial;
    sSlot[slot].wave = NULL;
    sSlot[slot].silent = 0;
    sSlot[slot].keep = 0;
    sSlot[slot].layers = 0;
    sSlot[slot].started = 0;
    UNLOCK();
    if (name == NULL || name[0] == '\0' || index < 0 || index >= LIST) {
        return;
    }
    if (portPlayAsVoiceNameless(name)) { /* (the remake's sounds on or not: the game's runs silent) */
        LOCK();
        if (sSlot[slot].serial == serial) {
            sSlot[slot].silent = 1;
        }
        UNLOCK();
        printf("[voice] %s muted (chapter 4: Mario has no name or body, slot %d)\n", name, slot);
        portLogFlushSoon();
        return;
    }
    if (!portRemakeSfxActive()) {
        return;
    }
    why[0] = '\0';
    if (!sQuietRead) {
        quietRead();
    }
    if (sQuiet[index]) { /* (the remake's came out too quiet: the game's) */
        if (logAll()) {
            printf("[remake sfx] %s: the game's (the remake's was too quiet, slot %d)\n", name, slot);
            portLogFlushSoon();
        }
        return;
    }
    {
        /* a scene the remake plays as one sound: its start plays that, its later parts nothing */
        int keep;
        const char* scene = sceneSound(name, &keep);
        if (scene != NULL && strcmp(scene, "-") == 0) {
            LOCK();
            if (sSlot[slot].serial == serial) {
                sSlot[slot].silent = 1;
            }
            UNLOCK();
            if (logAll()) {
                printf("[remake sfx] %s -> nothing (a later part of the remake's one scene sound, slot %d)\n", name,
                       slot);
                portLogFlushSoon();
            }
            return;
        }
        if (scene != NULL) {
            const char* via;
            const int pick = findSound(scene, &via);
            if (pick < 0 && rtNameHasKey(scene) && !rtNamesReady()) {
                sPickStale = 1;
            }
            const Pitch p = pitchOf(scene, via);
            const int top = topOf(scene);
            if (armTop(slot, serial, top, top) != NULL) {
                char k1[20], more[64];
                printf("[remake sfx] %s -> %s (the scene's one sound%s%s, slot %d)\n", name, logKey(scene, k1),
                       keep ? ", plays out" : "", layersLog(slot, more, sizeof(more)), slot);
                portLogFlushSoon();
                LOCK();
                if (sSlot[slot].serial == serial) {
                    sSlot[slot].keep = keep;
                }
                UNLOCK();
                return;
            }
            if (pick >= 0 && (w = waveFor(pick, &p, why, sizeof(why))) != NULL) {
                char k1[20], k2[20];
                pitchLog(name, p);
                printf("[remake sfx] %s -> %s%s%s (the scene's one sound%s, slot %d)\n", name, logKey(scene, k1),
                       via != NULL ? " = " : "", via != NULL ? logKey(via, k2) : "", keep ? ", plays out" : "", slot);
                portLogFlushSoon();
                LOCK();
                if (sSlot[slot].serial == serial) {
                    armOne(&sSlot[slot], w, &p);
                    sSlot[slot].keep = keep;
                    sSlot[slot].cat = PORT_MIX_SFX;
                }
                UNLOCK();
                return;
            }
        }
    }
    if (sSpeakerBlip[0] != '\0' && strcmp(name, BLIP_NAME) == 0) {
        /* who talks has a blip of their own: that, else the table's */
        const int voice = sSpeakerPlain[0] != '\0' && seqOn() ? rspFind(sSpeakerBlip) : -1;
        if (voice >= 0 && armTop(slot, serial, voice, rspFind(sSpeakerPlain)) != NULL) {
            if (logAll()) {
                char k[20];
                printf("[remake sfx] %s -> %s (the speaker's, slot %d)\n", name, logKey(sSpeakerBlip, k), slot);
                portLogFlushSoon();
            }
            return;
        }
        if (strcmp(sLastBlip, sSpeakerBlip) != 0) {
            snprintf(sLastBlip, sizeof(sLastBlip), "%s", sSpeakerBlip);
            sLastBlipPick = findSound(sLastBlip, NULL);
            if (sLastBlipPick < 0 && rtNameHasKey(sLastBlip) && !rtNamesReady()) {
                sLastBlip[0] = '\0'; /* (looked up again: the names not known yet) */
                sPickStale = 1;
            }
        }
        const Pitch blip = pitchOf(sLastBlip, NULL);
        if (sLastBlipPick >= 0 && (w = waveFor(sLastBlipPick, &blip, why, sizeof(why))) != NULL) {
            if (logAll()) {
                char k[20];
                printf("[remake sfx] %s -> %s (the speaker's, slot %d)\n", name, logKey(sLastBlip, k), slot);
                portLogFlushSoon();
            }
            LOCK();
            if (sSlot[slot].serial == serial) {
                const Pitch flat = {0};
                armOne(&sSlot[slot], w, &flat);
                sSlot[slot].cat = PORT_MIX_SFX;
            }
            UNLOCK();
            return;
        }
    }
    if (sPick[index] == -2) {
        char buf[96];
        const char* pair = portRemakeSfxPair(name, buf, sizeof(buf));
        const char* via = NULL;
        sPick[index] = pair != NULL ? findSound(pair, &via) : -1;
        if (sPick[index] < 0 && pair != NULL && rtNameHasKey(pair) && !rtNamesReady()) {
            /* (a key: the names not known yet; the game's for now, looked up again once they are) */
            sPick[index] = -2;
            sPickStale = 1;
            if (logAll()) {
                printf("[remake sfx] %s: the game's for now (the remake's names aren't known yet, slot %d)\n", name,
                       slot);
                portLogFlushSoon();
            }
            return;
        }
        if (via != NULL && !sLogged[index]) {
            char k1[20], k2[20];
            sLogged[index] = 1;
            printf("[remake sfx] %s -> %s, the remake's voice for %s\n", name, logKey(via, k1), logKey(pair, k2));
            portLogFlushSoon();
        }
        sStep[index] = 0;
        if (pair != NULL && pair != buf) { /* (the table's names last; buf is this call's) */
            if (strncmp(pair, "SE_SNK_FS_", 10) == 0) {
                sStep[index] = 1;
            } else if (strncmp(pair, "SE_CMN_Small_FS_", 16) == 0 || strncmp(pair, "SE_CMN_Mid_FS_", 14) == 0) {
                sStep[index] = 2;
            }
            sStepName[index] = pair;
        }
        if (sPick[index] < 0 && !sLogged[index] && topOf(pair) < 0) {
            sLogged[index] = 1;
            printf("[remake sfx] %s: the game's (no remake counterpart)\n", name);
            portLogFlushSoon();
        }
    }
    if (sPick[index] >= 0 && sStep[index] == 1) {
        /* Mario's step: its material is the floor (the part of the name between its prefix and its number) */
        const char* mat = sStepName[index] + 10;
        const char* end = strrchr(mat, '_');
        size_t n = end != NULL && end > mat ? (size_t)(end - mat) : strlen(mat);
        snprintf(sFloor, sizeof(sFloor), "%.*s", (int)n, mat);
    }
    if (sPick[index] >= 0 && sStep[index] == 2 && sFloor[0] != '\0') {
        /* a foot on that floor: its name with the floor's material in place of its own, if the remake has it */
        const char* t = sStepName[index];
        const char* mat = strstr(t, "_FS_");
        size_t len = strlen(t);
        if (mat != NULL && len > 0 && t[len - 1] >= '0' && t[len - 1] <= '9') {
            char step[96];
            int pick;
            snprintf(step, sizeof(step), "%.*s%s%c", (int)(mat + 4 - t), t, sFloor, t[len - 1]);
            pick = findSound(step, NULL);
            const Pitch p = pitchOf(step, NULL);
            const int top = topOf(step);
            if ((w = armTop(slot, serial, top, top)) != NULL) {
                if (logAll()) {
                    char k[20], more[64];
                    printf("[remake sfx] %s -> %s (the floor's%s, slot %d)\n", name,
                           logKey(portNxSarName(sSar, w->sound), k), layersLog(slot, more, sizeof(more)), slot);
                    portLogFlushSoon();
                }
                return;
            }
            if (pick >= 0 && (w = waveFor(pick, &p, why, sizeof(why))) != NULL) {
                pitchLog(name, p);
                if (logAll()) {
                    char k[20];
                    printf("[remake sfx] %s -> %s (the floor's, slot %d)\n", name, logKey(step, k), slot);
                    portLogFlushSoon();
                }
                LOCK();
                if (sSlot[slot].serial == serial) {
                    armOne(&sSlot[slot], w, &p);
                    sSlot[slot].cat = PORT_MIX_SFX;
                }
                UNLOCK();
                return;
            }
        }
    }
    if (sTop[index] == -2) {
        char buf[96];
        sTop[index] = topOf(portRemakeSfxPair(name, buf, sizeof(buf)));
        if (sTop[index] < 0 && seqOn() && !rsTablesReady() && !rvDataFailed()) {
            sTop[index] = -2; /* (asked again once the tables are read) */
        }
    }
    if (sTop[index] >= 0 && (w = armTop(slot, serial, sTop[index], sTop[index])) != NULL) {
        if (!sLogged[index] || logAll()) {
            char k[20], more[64];
            sLogged[index] = 1;
            printf("[remake sfx] %s -> %s%s (slot %d%s)\n", name, logKey(portNxSarName(sSar, w->sound), k),
                   w->loopEnd != 0 ? ", looping" : "", slot, layersLog(slot, more, sizeof(more)));
            portLogFlushSoon();
        }
        return;
    }
    if (sPick[index] >= 0) {
        char buf[96];
        Pitch p;
        const char* pair;
        if (!sPitchKnown[index]) {
            pair = portRemakeSfxPair(name, buf, sizeof(buf));
            sPickPitch[index] = pitchOf(pair, portNxSarName(sSar, sPick[index]));
            sPitchKnown[index] = (unsigned char)rsTablesReady(); /* (else asked again once they are read) */
        }
        p = sPickPitch[index];
        w = waveFor(sPick[index], &p, why, sizeof(why));
        if (w == NULL) {
            char k[20];
            printf("[remake sfx] %s: the game's (%s can't be read: %s)\n", name,
                   logKey(portNxSarName(sSar, sPick[index]), k), why);
            portLogFlushSoon();
            sPick[index] = -1;
            sLogged[index] = 1;
            return;
        }
        if (!sLogged[index] || logAll()) {
            char k[20];
            sLogged[index] = 1;
            printf("[remake sfx] %s -> %s%s (slot %d)\n", name, logKey(portNxSarName(sSar, sPick[index]), k),
                   w->loopEnd != 0 ? ", looping" : "", slot);
            portLogFlushSoon();
        }
        pitchLog(name, p);
        LOCK();
        if (sSlot[slot].serial == serial) {
            armOne(&sSlot[slot], w, &p);
            sSlot[slot].cat = PORT_MIX_SFX;
        }
        UNLOCK();
    } else if (logAll()) {
        printf("[remake sfx] %s: the game's (slot %d)\n", name, slot);
        portLogFlushSoon();
    }
}

/* a slot's remake sound ended (or was cut): its loudest against the game's own on the same slot */
/* the gain that brings remake rms (its own level, peak its loudest) to the game's, within the limits */
static float matchFor(double game, double rms, float peak) {
    float m = rms > 0.5 ? (float)(game / rms) : MATCH_MAX;
    m = m < MATCH_MIN ? MATCH_MIN : m > MATCH_MAX ? MATCH_MAX : m;
    if (m > 1.f && peak * m > MATCH_PEAK) {
        m = peak > 0.f && MATCH_PEAK / peak > 1.f ? MATCH_PEAK / peak : 1.f;
    }
    return m;
}

static void parityCheck(int slot, int index, float peak, double rms, float loud, int learned, float match, int cut) {
    const int seen = salPcTagRmsPeek(slot + 1); /* (over the part heard so far: louder than game when it is a part) */
    const int game = salPcTagRmsTake(slot + 1);
    /* (cut: the game stopped its sound or took its slot again. Before PARITY_MS of it were heard, the game's level is
       a part's, read over the whole window: low against the remake's whole wave. Learned, that cut a sound played
       again quickly (a cursor, steps, hits) by up to 12 dB for good, or sent it back to the game's as QUIETER; with
       the music on, as good as missing. Nothing is judged or learned from such a part) */
    const int part = cut && seen > game + 1;
    /* (the remake's wave measured whole: a one-shot plays out after the game's sound ends, so what the mixer had
       counted by then was a part cut short. STATUS_WINDOW_SLIDE1, a 50 ms game sound, read its remake 12 dB low and
       learned a +12 dB boost that played it 14 dB over the game's and clipped) */
    const char* name = index >= 0 ? portPsndSfxName(index) : NULL;
    float m, gdb, rdb, mdb;
    salPcTagPeakTake(slot + 1);
    if (index < 0 || name == NULL || part || gameSilent(index)) {
        return; /* (gameSilent: what the measure heard was another voice's) */
    }
    /* (a swell: a wave whose head is more than PARITY_DB under its own loudest window, as the remake's cutscene sounds
       for the game's song-type effects are (#h44bb1a9f2d2ca8d7 for the pedestal's map, -60 dB at its first 250 ms and
       -26 dB a second later). Its head against the game's said nothing of the sound: the map's was found QUIETER and
       the game's played from then on, and a learned boost would have put every later play 12 dB over. Judged whole:
       its loudest window, and nothing learned from the head; the remake's own level, at the game's volume) */
    const int swell = loud > 0.f && rms * 3.1623 < (double)loud;
    /* (QUIETER only when even the remake's loudest window is PARITY_DB under the game's: a head a few dB under its
       body against a loud game head (the game's song-type effects, SFX_OFF3_VIEW_ROOM1 -29 against -12) sent a sound
       the remake has at full back to the game's) */
    const double judged = loud > rms ? (double)loud : rms;
    gdb = 20.f * log10f((float)(game > 0 ? game : 1) / 32768.f);
    rdb = 20.f * log10f((float)(judged > 1.0 ? judged : 1.0) / 32768.f);
    m = learned ? match : swell ? 1.f : game >= PARITY_HEARD ? matchFor(game, rms, peak) : 1.f;
    mdb = 20.f * log10f(m);
    /* (measured at the start, learned 2: its level stays the measure's, but a play the game makes louder than measured
       (the first star point of a battle, 10 dB over the later ones) only falls back to the game's own when even the
       most it could be brought up wouldn't reach) */
    if (game >= PARITY_HEARD &&
        rdb + (learned == 2 ? 20.f * log10f(fmaxf(m, matchFor(game, rms, peak))) : mdb) < gdb - PARITY_DB) {
        /* (the remake's silent, or too quiet to bring up: the game's own from now on) */
        printf("[sfx parity] %s: QUIETER, the remake's %.1f dB RMS (%+.1f dB at most) against the game's %.1f dB "
               "(slot %d); the game's plays from now on\n",
               name, rdb, mdb, gdb, slot);
        portLogFlushSoon();
        sQuiet[index] = 1;
        quietAdd(name);
        return;
    }
    if (!learned && !swell && game >= PARITY_HEARD && rms > 0.5) {
        sMatch[index] = m;
        levelAdd(name, mdb);
    }
    if (logAll()) {
        printf("[sfx parity] %s: the remake's %.1f dB RMS %+.1f dB, the game's %.1f dB (slot %d)%s\n", name, rdb, mdb,
               gdb, slot, swell ? " (a swell: judged by its loudest window)" : "");
        portLogFlushSoon();
    }
}

int portRemakeSfxCategory(int slot, unsigned serial, int cat) {
    int armed;
    if (slot < 0 || slot >= SLOTS) {
        return cat;
    }
    LOCK();
    armed = sSlot[slot].serial == serial && (sSlot[slot].wave != NULL || sSlot[slot].silent);
    if (armed && cat == PORT_MIX_SILENT) {
        sSlot[slot].wave = NULL; /* (Paper Mario 64's sound took the slot) */
        sSlot[slot].silent = 0;
        armed = 0;
    } else if (armed) {
        sSlot[slot].cat = cat == PORT_MIX_AMBIENCE ? PORT_MIX_AMBIENCE : PORT_MIX_SFX;
    }
    UNLOCK();
    return armed ? PORT_MIX_SILENT : cat;
}

static int sHanded, sHandedTo, sHandedIndex; /* (startVoices' hand-over, logged outside the lock) */
static unsigned sHandedPos;

/* a voice fading out over at least frames, or its row's own release when that's longer */
static void letGo(Voice* v, int frames) {
    const int own = (int)(v->l.release * (RATE / 1000.f));
    if (v->fade == 0) {
        if (v->wait != 0) { /* (not started yet: never) */
            v->wave->users--;
            v->wave = NULL;
            return;
        }
        v->fade = v->fadeOf = own > frames ? own : frames;
    }
}

static unsigned sFightBorn; /* (sBorn as the fight began) */

void portRemakeSfxFightOut(int ms) {
    int i;
    LOCK();
    for (i = 0; i < VOICES && sBattle; i++) {
        if (sVoice[i].wave != NULL && (int)(sVoice[i].born - sFightBorn) > 0) {
            letGo(&sVoice[i], ms * (RATE / 1000));
        }
    }
    UNLOCK();
}

/* a free voice (under the lock): else the oldest one let finish; -1 none */
static int freeVoice(void) {
    int i, pick = -1;
    for (i = 0; i < VOICES; i++) {
        if (sVoice[i].wave == NULL) {
            return i;
        }
        if (sVoice[i].owner < 0 && (pick < 0 || sVoice[i].born < sVoice[pick].born)) {
            pick = i;
        }
    }
    if (pick >= 0) {
        sVoice[pick].wave->users--;
        sVoice[pick].wave = NULL;
    }
    return pick;
}

/* the voices for slot's sound (under the lock): RSP_OK, or why the remake's own limits keep it out */
static int startVoices(int slot) {
    Slot* s = &sSlot[slot];
    RspPlay* p = &s->play;
    const unsigned play = ++sPlayNo ? sPlayNo : ++sPlayNo;
    float thin = 1.f, thinLow = 0.f;
    int i, k, handed = 0;
    if (s->index >= 0) {
        /* the same looping sound the game just ended by itself and starts again: its voices go on */
        for (i = 0; i < VOICES; i++) {
            Voice* v = &sVoice[i];
            if (v->wave != NULL && v->wave->loopEnd != 0 && v->owner < 0 && v->linger > 0 && v->fade == 0 &&
                v->index == s->index && (p->top >= 0 ? v->l.path[0] == p->top : v->wave == s->wave)) {
                sHanded = 1;
                sHandedTo = slot;
                sHandedIndex = s->index;
                sHandedPos = (unsigned)v->pos;
                v->owner = slot;
                v->serial = s->serial;
                v->linger = 0;
                v->vol = s->vol;
                v->pan = s->pan;
                v->cat = s->cat;
                v->match = s->match;
                handed = 1;
            }
        }
        if (handed) {
            return RSP_OK;
        }
    }
    if (p->top >= 0 && limitsOn()) {
        static RspLive live[VOICES];
        static unsigned char stop[VOICES];
        const double now = nowMs();
        int why;
        for (i = 0; i < VOICES; i++) {
            const Voice* v = &sVoice[i];
            live[i].used = v->wave == NULL || v->l.path[0] < 0 ? 0 : v->fade > 0 ? 2 : 1;
            live[i].play = v->play;
            live[i].start = (float)(v->startMs - now);
            live[i].group = v->l.group;
            live[i].priority = v->l.priority;
            memcpy(live[i].path, v->l.path, sizeof(live[i].path));
            stop[i] = 0;
        }
        why = rspAdmit(p, play, 0.f, live, VOICES, stop, &thin, &thinLow);
        for (i = 0; i < VOICES; i++) {
            if (stop[i] != 0 && sVoice[i].wave != NULL) {
                if (stop[i] == 1) {
                    sVoice[i].l.release = 0.f; /* (at once) */
                }
                sVoice[i].owner = -1;
                letGo(&sVoice[i], FADE_FRAMES);
            }
        }
        if (why != RSP_OK) {
            return why;
        }
    }
    for (k = 0; k < p->layers; k++) {
        const RspLayer* l = &p->layer[k];
        Wave* w = s->waves[l->id];
        Voice* v;
        int same = 0, oldest = -1;
        /* one wave started over and over (a crowd member's sound for each of a hundred members): no more than SAME_WAVE
           of it at once, so a long wave doesn't pile up on itself into a roar (where the remake has no limit for it) */
        for (i = 0; i < VOICES; i++) {
            if (sVoice[i].wave == w && sVoice[i].fade == 0 && sVoice[i].play != play) {
                same++;
                if (oldest < 0 || sVoice[i].born < sVoice[oldest].born) {
                    oldest = i;
                }
            }
        }
        if (same >= SAME_WAVE && (p->top < 0 || !limitsOn() || !rspLimited(p))) {
            sVoice[oldest].owner = -1;
            letGo(&sVoice[oldest], FADE_FRAMES);
        }
        if ((i = freeVoice()) < 0) {
            break;
        }
        v = &sVoice[i];
        memset(v, 0, sizeof(*v));
        v->wave = w;
        v->owner = slot;
        v->serial = s->serial;
        v->pos = l->start * (RATE / 1000.0);
        v->step = (double)w->rate * w->pitch / RATE;
        if (l->pitchRandom != 0.f) {
            v->step *= exp2f(l->pitchRandom);
        }
        v->vol = s->vol;
        v->pan = s->pan;
        v->cat = s->cat;
        v->born = ++sBorn;
        v->match = s->match;
        v->index = s->index;
        v->l = *l;
        v->l.volume *= thin;
        v->thin = thinLow;
        v->play = play;
        v->startMs = nowMs() + l->delay;
        v->wait = l->stage > 0 ? HELD : (int)(l->delay * (RATE / 1000.f));
        v->env = 1.f;
        v->bend = 1.0;
        w->users++;
    }
    if (p->triggerCount > 0 && limitsOn()) {
        rspEventStart(p, play);
        for (i = 0; i < (int)(sizeof(sEvents) / sizeof(sEvents[0])); i++) {
            if (sEvents[i] == 0) {
                sEvents[i] = play;
                break;
            }
        }
    }
    return RSP_OK;
}

/* (under the lock, as the slot's sound starts) its level from the game's sound measured at the start: both at the
   game entry's volume, each one's loudest SFX_LEVELS_WINDOW_MS, so the first play is at the game's loudness as every
   later one is (learned from the first play, the first one came out up to 12 dB too loud: the remake's waves are
   mostly louder than the game's). Not measured: learned as it plays (portRemakeSfxFrame), from a safe start
   (mixChunk) */
static void measuredMatch(Slot* s) {
    unsigned fx;
    int vol = 127, pitch;
    float game;
    s->measured = 0;
    s->entryVol = s->index >= 0 && portPsndSfxInfo(s->index, &fx, &vol, &pitch) ? vol : 127;
    game = s->index >= 0 ? portSfxGameLevel(s->index) : 0.f;
    if (game > 0.f && s->entryVol > 0 && s->wave != NULL && s->loud > 0.f) {
        const float raw = LEVEL * salPcVolCurve((float)s->entryVol / 127.0f);
        s->match = matchFor(game, raw * s->loud, raw * s->refPeak);
        s->learned = 1;
        s->measured = 1;
    }
}

void portRemakeSfxSlot(int slot, unsigned serial, int volume, int pan) {
    int i, refused = RSP_OK, refusedIndex = -1;
    if (slot < 0 || slot >= SLOTS) {
        return;
    }
    LOCK();
    if (sSlot[slot].serial == serial && sSlot[slot].wave != NULL) {
        Slot* s = &sSlot[slot];
        s->vol = volume < 0 ? 0 : volume > 127 ? 127 : volume;
        s->pan = pan < 0 ? 0 : pan > 127 ? 127 : pan;
        s->live = 2;
        if (!s->started) {
            s->started = 1;
            measuredMatch(s);
            refused = startVoices(slot);
            if (refused != RSP_OK) { /* (the game's own goes on, silent, for what waits on it) */
                refusedIndex = s->index;
                s->wave = NULL;
                s->silent = 1;
            }
        }
        for (i = 0; i < VOICES; i++) {
            if (sVoice[i].wave != NULL && sVoice[i].owner == slot && sVoice[i].serial == serial) {
                sVoice[i].vol = s->vol;
                sVoice[i].pan = s->pan;
                sVoice[i].match = s->match;
            }
        }
    }
    i = sHanded && sHandedTo == slot ? slot : -1;
    sHanded = 0;
    UNLOCK();
    if (refused != RSP_OK && logAll()) {
        static const char* const kWhy[] = {"", "too soon after its last", "as many of it as may play", "its group is full"};
        const char* nm = portPsndSfxName(refusedIndex);
        printf("[remake sfx] %s refused: limit (%s, slot %d)\n", nm != NULL ? nm : "?", kWhy[refused & 3], slot);
        portLogFlushSoon();
    }
    if (i >= 0) {
        const char* nm = portPsndSfxName(sHandedIndex);
        printf("[remake sfx] %s goes on in slot %d at its frame %u (the same loop, the game's part again: not from "
               "its start)\n",
               nm != NULL ? nm : "?", slot, sHandedPos);
        portLogFlushSoon();
    }
}

/* the voices of slot: stopped (a short fade), or let finish (a one-shot plays out; a looping one lingers a few
   frames for the same sound again, then fades) */
static void releaseSlot(int slot, int stop) {
    int i;
    for (i = 0; i < VOICES; i++) {
        Voice* v = &sVoice[i];
        if (v->wave == NULL || v->owner != slot || v->serial != sSlot[slot].serial) {
            continue;
        }
        v->owner = -1;
        v->index = sSlot[slot].index;
        if (stop) {
            v->linger = 0;
            letGo(v, FADE_FRAMES);
        } else if (v->wave->loopEnd != 0 && v->fade == 0) {
            v->linger = LINGER_FRAMES;
        }
    }
}

void portRemakeSfxOff(int slot) {
    int pDo = 0, pIndex = -1, pLearned = 0;
    float pPeak = 0.f, pMatch = 1.f;
    double pRms = 0.0;
    float pLoud = 0.f;
    if (slot < 0 || slot >= SLOTS) {
        return;
    }
    LOCK();
    if (sSlot[slot].wave != NULL && sSlot[slot].started) {
        pDo = 1;
        pLoud = sSlot[slot].loudAll;
        pIndex = sSlot[slot].index;
        pPeak = slotPeak(slot);
        pRms = sSlot[slot].rmsHead > 0.f ? sSlot[slot].rmsHead
                                         : sqrt(sSlot[slot].energy / (PARITY_MS * RATE / 1000.0));
        pLearned = sSlot[slot].learned + sSlot[slot].measured; /* (2: measured at the start) */
        pMatch = sSlot[slot].match;
    }
    releaseSlot(slot, !sSlot[slot].keep); /* (a scene's one sound plays out; a loop still fades) */
    sSlot[slot].wave = NULL;
    sSlot[slot].silent = 0;
    sSlot[slot].keep = 0;
    sSlot[slot].live = 0;
    UNLOCK();
    if (pDo) {
        parityCheck(slot, pIndex, pPeak, pRms, pLoud, pLearned, pMatch, 1); /* (stopped by the game) */
    }
}

/* ---- Sounds with no slot of the game's ---- */

#define OWN_HANDLE 0x40000000 /* (no id of the game's has it with a slot this far up) */
static unsigned sOwnSerial;
static int sOwnCat = PORT_MIX_SFX; /* (portRemakeSfxOwnAmbience's) */

int portRemakeSfxOwn(const char* name, const char* plain, int gcSound, int volume) {
    const int index = gcSound & (LIST - 1);
    const int top = seqOn() && portRemakeSfxActive() && rvDataLoad() ? rspFind(name) : -1;
    int i, level, why, handle = 0;
    Slot* s;
    if (top < 0) {
        return -1;
    }
    level = plain != NULL ? rspFind(plain) : top;
    if (psndGetFlag() & PSND_FLAG_SFX_OFF) {
        return 0;
    }
    if (!sQuietRead) {
        quietRead();
    }
    LOCK();
    for (i = SLOTS; i < SLOTS + OWN_SLOTS && sSlot[i].wave != NULL; i++) {
    }
    UNLOCK();
    if (i == SLOTS + OWN_SLOTS) {
        return 0; /* (all taken: not heard, as with the game's) */
    }
    s = &sSlot[i];
    LOCK();
    memset(s, 0, sizeof(*s));
    s->serial = ++sOwnSerial & 0x3FFFFF;
    s->index = index;
    s->heardAt = -1;
    UNLOCK();
    if (armTop(i, s->serial, top, level >= 0 ? level : top) == NULL) {
        return -1;
    }
    LOCK();
    s->pan = 64;
    s->started = 1;
    s->cat = sOwnCat;
    measuredMatch(s);
    if (!s->measured) { /* (the game's own never plays beside it: nothing to follow) */
        s->match = sMatch[index] > 0.f ? sMatch[index] : 1.f;
        s->learned = 1;
    }
    s->vol = (s->entryVol > 0 ? s->entryVol : 127) * (volume < 0 ? 0 : volume > 127 ? 127 : volume) / 127;
    why = startVoices(i);
    if (why != RSP_OK) {
        s->wave = NULL;
    } else {
        handle = OWN_HANDLE | (int)(s->serial << 5) | (i - SLOTS);
    }
    UNLOCK();
    if (logAll()) {
        char k[20];
        printf("[remake sfx] own %s%s (slot %d)\n", logKey(name, k), why != RSP_OK ? " refused: limit" : "", i);
        portLogFlushSoon();
    }
    return handle;
}

/* the slot of a handle still playing, -1 none */
static int ownSlot(int handle) {
    const int slot = SLOTS + (handle & 31);
    if (handle <= 0 || !(handle & OWN_HANDLE) || slot >= SLOTS + OWN_SLOTS || sSlot[slot].wave == NULL ||
        sSlot[slot].serial != ((unsigned)(handle & ~OWN_HANDLE) >> 5)) {
        return -1;
    }
    return slot;
}

int portRemakeSfxOwnAmbience(const char* name, int gcSound, int volume) {
    int handle;
    sOwnCat = PORT_MIX_AMBIENCE;
    handle = portRemakeSfxOwn(name, NULL, gcSound, volume);
    sOwnCat = PORT_MIX_SFX;
    return handle;
}

void portRemakeSfxOwnVolume(int handle, int volume) {
    const int slot = ownSlot(handle);
    int i;
    if (slot < 0) {
        return;
    }
    LOCK();
    sSlot[slot].vol = (sSlot[slot].entryVol > 0 ? sSlot[slot].entryVol : 127) *
                      (volume < 0 ? 0 : volume > 127 ? 127 : volume) / 127;
    for (i = 0; i < VOICES; i++) {
        if (sVoice[i].wave != NULL && sVoice[i].owner == slot && sVoice[i].serial == sSlot[slot].serial) {
            sVoice[i].vol = sSlot[slot].vol;
        }
    }
    UNLOCK();
}

int portRemakeSfxOwnPlays(int handle) {
    return ownSlot(handle) >= 0;
}

void portRemakeSfxOwnStop(int handle) {
    const int slot = ownSlot(handle);
    if (slot >= 0) {
        LOCK();
        releaseSlot(slot, 1);
        sSlot[slot].wave = NULL;
        UNLOCK();
    }
}

/* (under the lock) each one's slot is free again once its voices have ended; none outlives its part of the game (a
   loop nobody stopped) */
static void ownFrame(void) {
    static int sSeq = -1;
    const int seq = seqGetSeq(), left = sSeq >= 0 && seq != sSeq;
    int i, k;
    sSeq = seq;
    for (i = SLOTS; i < SLOTS + OWN_SLOTS; i++) {
        int loops = 0;
        if (sSlot[i].wave == NULL || !sSlot[i].started) {
            continue;
        }
        for (k = 0; k < VOICES; k++) {
            if (sVoice[k].wave != NULL && sVoice[k].owner == i && sVoice[k].serial == sSlot[i].serial) {
                loops |= sVoice[k].wave->loopEnd != 0 ? 2 : 1;
            }
        }
        if (loops == 0 || (left && loops >= 2)) {
            releaseSlot(i, 1);
            sSlot[i].wave = NULL;
        }
    }
}

void portRemakeUiSfxStop(int handle) {
    if (handle > 0 && (handle & OWN_HANDLE)) {
        portRemakeSfxOwnStop(handle);
    } else if (handle > 0) {
        psndSFXOff(handle);
    }
}

/* Tests: $TTYD_REMAKE_SFX_COVERAGE=1 logs once how many of the game's sounds have the remake's ("1+": and names
 * each one that has none; "12": and each pairing, "pair SFX_X -> #key", the remake sound it plays);
 * $TTYD_REMAKE_SFX_PLAY="SFX_A,SFX_B" ("#h...": the remake's own of that key) plays each once, 90 frames apart (sounds no scene of a short run reaches);
 * "+N" in the list puts the next one N frames on instead (first in the list: the first one N frames later) */
static void testHooks(void) {
    static int covered, playAt = 120;
    static const char* playNext;
    const char* e;
    if (!covered && (e = getenv("TTYD_REMAKE_SFX_COVERAGE")) != NULL && e[0] == '1' && portRemakeSfxActive()) {
        int i, n = portPsndSfxCount(), all = 0, table = 0, own = 0, voice = 0;
        covered = 1;
        for (i = 0; i < n; i++) {
            const char* gc = portPsndSfxName(i);
            char buf[96];
            const char *pair, *via;
            if (gc == NULL || gc[0] == '\0') {
                continue;
            }
            all++;
            pair = portRemakeSfxPair(gc, buf, sizeof(buf));
            if (pair != NULL && findSound(pair, &via) >= 0) {
                if (e[1] == '2') { /* ("12": every pairing, the remake sound each one plays: remake_sfx_pair_audit) */
                    char k[20];
                    printf("[remake sfx] pair %s -> %s\n", gc, logKey(via != NULL ? via : pair, k));
                }
                if (via != NULL) {
                    voice++;
                } else if (pair == buf) {
                    own++;
                } else {
                    table++;
                }
            } else if (e[1] == '+') { /* ("1+": each one that has none, named) */
                char k[20];
                printf("[remake sfx] none for %s%s%s\n", gc, pair != NULL ? ": " : "",
                       pair != NULL ? (pair == buf ? "its own name isn't in the archive" : logKey(pair, k)) : "");
            }
        }
        printf("[remake sfx] coverage: %d of %d sounds play the remake's (%d by the table, %d by its own name, %d "
               "through a remake voice name)\n",
               table + own + voice, all, table, own, voice);
        portLogFlushSoon();
    }
    if (playNext == NULL) {
        playNext = getenv("TTYD_REMAKE_SFX_PLAY");
        if (playNext == NULL) {
            playNext = "";
        }
    }
    if (playNext[0] != '\0' && --playAt <= 0) {
        char one[96];
        size_t n = strcspn(playNext, ",");
        snprintf(one, sizeof(one), "%.*s", (int)(n < sizeof(one) ? n : sizeof(one) - 1), playNext);
        playNext += n + (playNext[n] == ',');
        playAt = 90;
        if (one[0] == '+') { /* (a leading "+N": wait N frames more first, e.g. for the room to load) */
            playAt = atoi(one + 1) > 0 ? atoi(one + 1) : 1;
            return;
        }
        printf("[remake sfx] test plays %s\n", one);
        portLogFlushSoon();
        if (one[0] == '#') { /* ("#h...": the remake's own by its key, or the menu's cursor) */
            portRemakeUiSfx(one, 0x20005);
        } else {
            psndSFXOn(one);
        }
        if (playNext[0] == '+') { /* ("+N": the next one N frames on, not 90) */
            playAt = atoi(playNext + 1) > 0 ? atoi(playNext + 1) : 1;
            n = strcspn(playNext, ",");
            playNext += n + (playNext[n] == ',');
        }
    }
}

static int sGroupSaid[32], sGroupSaidN; /* (tests: the groups whose level moved, logged outside the lock) */
static int sStuck[8], sStuckN; /* (tests: portRemakeSfxFrame's stuck loops, logged outside the lock) */

/* (under the lock) the sounds that turn others down: let go once none of their voices is left; and each group's volume
   and low-pass now */
/* (under the lock) a menu up over the field: the sounds playing wait, the ambience begun under it too; the menu's own
   and the text's, begun as it comes up or later, play. A new room has none of the last one's */
#define HELD_MS 150.0 /* (ours: a menu's opening sound begins this long before the menu is up at most) */
static void heldFrame(void) {
    static int sWas;
    static double sAt;
    int held, i;
    const float back = portRemakeSndEnvHeldGain(&held);
    if (held && !sWas) {
        sAt = nowMs() - HELD_MS;
    }
    sWas = held;
    for (i = 0; i < VOICES; i++) {
        Voice* v = &sVoice[i];
        if (v->wave == NULL) {
            continue;
        }
        if (held) {
            v->held |= v->cat == PORT_MIX_AMBIENCE || v->startMs - v->l.delay < sAt;
        } else if (v->held && seqGetSeq() == SEQ_MAP_CHANGE) {
            v->wave->users--;
            v->wave = NULL;
        } else if (back >= 1.f) {
            v->held = 0;
        }
    }
}

static void houseGroups(void) {
    static const char* const kKey[2] = {"#hd39ff1ea05a173d4", "#h4021be680f49db3f"};
    int g, k;
    if (sHouseGroup[0] != -2 || !rspReady()) {
        return;
    }
    sHouseGroup[0] = sHouseGroup[1] = -1;
    for (g = 0; g < rspGroupCount() && g < GROUPS; g++) {
        for (k = 0; k < 2; k++) {
            if (rtNameEq(kKey[k], rspGroupName(g))) {
                sHouseGroup[k] = g;
            }
        }
    }
}

int portRemakeEnvVolume(int slot, int volume) {
    float g, want;
    int v;
    if (slot < 0 || slot >= SLOTS || volume <= 0 || !portRemakeSfxActive() || sSlot[slot].wave != NULL ||
        sSlot[slot].silent) {
        return volume;
    }
    g = portRemakeSndEnvAmbGain();
    if (g >= 1.f) {
        return volume;
    }
    want = salPcVolCurve((float)volume / 127.f) * g;
    for (v = volume; v > 0 && salPcVolCurve((float)v / 127.f) > want; v--) {
    }
    return v;
}

static void playsFrame(void) {
    int i, k;
    for (i = 0; i < (int)(sizeof(sEvents) / sizeof(sEvents[0])); i++) {
        for (k = 0; sEvents[i] != 0 && k < VOICES; k++) {
            if (sVoice[k].wave != NULL && sVoice[k].fade == 0 && sVoice[k].play == sEvents[i]) {
                break;
            }
        }
        if (sEvents[i] != 0 && k == VOICES) {
            rspEventEnd(sEvents[i]);
            sEvents[i] = 0;
        }
    }
    if (rsTablesReady() && limitsOn()) {
        rspEventStep(1000.f / 60.f);
        for (i = 0; i < GROUPS; i++) {
            const float was = sGroup[i][0], low = sGroup[i][1];
            sGroup[i][0] = rspGroupVolume(i);
            sGroup[i][1] = rspGroupMuffle(i);
            if (logAll() && (was != sGroup[i][0] || low != sGroup[i][1]) && sGroupSaidN < 32) {
                sGroupSaid[sGroupSaidN++] = i;
            }
        }
    } else {
        for (i = 0; i < GROUPS; i++) {
            sGroup[i][0] = 1.f;
            sGroup[i][1] = 0.f;
        }
    }
}

static volatile int sLimitOn; /* (the final limiter on: game thread, a frame's; read by the mixer) */

void portRemakeSfxFrame(void) {
    int i, ended[SLOTS], endedIndex[SLOTS], endedLearned[SLOTS], endedCount = 0;
    float endedPeak[SLOTS], endedMatch[SLOTS];
    double endedRms[SLOTS];
    float endedLoud[SLOTS];
    unsigned duck = 0;
    sFrameNo++;
    testHooks();
    tellFrame();
    if (sPickStale && rtNamesReady()) {
        /* (the names known now: the sounds looked up before them are looked up again) */
        sPickStale = 0;
        for (i = 0; i < LIST; i++) {
            if (sPick[i] < 0) {
                sPick[i] = -2;
                sLogged[i] = 0;
            }
        }
        sLastBlip[0] = '\0';
        sLastBlipPick = -1;
        printf("[remake sfx] the remake's names are known now: its sounds looked up again\n");
        portLogFlushSoon();
    }
    if (sDuckStale && sSar != NULL && rvDataLoad()) {
        /* (the sound tables read now: the waves cached before them get their ducking and what they send to the room's
           echo) */
        int n = 0, dry = 0;
        sDuckStale = 0;
        for (i = 0; i < (int)(sizeof(sWaves) / sizeof(sWaves[0])); i++) {
            /* (this archive's waves only: one kept from before dropAll, still playing, is another archive's index) */
            if (sWaves[i].pcm != NULL && sWaves[i].sound >= 0 && sWaves[i].gen == sArchiveGen) {
                const char* name = portNxSarName(sSar, sWaves[i].sound);
                const unsigned d = portRemakeDuckKindsFor(name);
                const float a = portRemakeReverbSend(name, 0), b = portRemakeReverbSend(name, 1);
                LOCK();
                sWaves[i].duck = d;
                dry += (a > 0.f || b > 0.f) && sWaves[i].send[0] == 0.f && sWaves[i].send[1] == 0.f;
                sWaves[i].send[0] = a;
                sWaves[i].send[1] = b;
                UNLOCK();
                n++;
            }
        }
        printf("[remake sfx] the sound tables are read now: %d cached sounds' ducking and echo set (%d were kept "
               "without a room's echo)\n",
               n, dry);
        portLogFlushSoon();
    }
    if (sSar != NULL && rsTablesReady()) {
        rmvReady(); /* (the voices scripts choose: read once, on the scripts' thread) */
    }
    LOCK();
    if (!sBattle && seqGetSeq() == SEQ_BATTLE) {
        sFightBorn = sBorn;
    }
    sBattle = seqGetSeq() == SEQ_BATTLE;
    playsFrame();
    houseGroups();
    heldFrame();
    ownFrame();
    for (i = 0; i < VOICES; i++) { /* (a looping voice whose sound ended: faded once nobody took it on) */
        if (sVoice[i].wave != NULL && sVoice[i].linger > 0 && sVoice[i].owner < 0 && !sVoice[i].held &&
            --sVoice[i].linger == 0) {
            letGo(&sVoice[i], FADE_FRAMES);
        }
    }
    if (logAll()) {
        /* tests: a looping voice no slot can stop any more (its slot taken by another sound) would play on for good
           under what follows: "[remake sfx] STUCK LOOP" (none since portRemakeSfxArm lets the old one go) */
        static int sStuckSaid;
        for (i = 0; i < VOICES && sStuckSaid < 8; i++) {
            const Voice* v = &sVoice[i];
            if (v->wave != NULL && v->fade == 0 && v->wave->loopEnd != 0 && v->owner >= 0 &&
                sSlot[v->owner].serial != v->serial) {
                sStuckSaid++;
                sStuck[sStuckN < 8 ? sStuckN++ : 7] = v->index;
            }
        }
    }
    for (i = 0; i < VOICES; i++) { /* (the remake's music ducks under these while they play) */
        if (sVoice[i].wave != NULL && sVoice[i].fade == 0) {
            duck |= sVoice[i].wave->duck;
        }
    }
    for (i = 0; i < SLOTS; i++) {
        Slot* s = &sSlot[i];
        if (s->wave == NULL || !s->started) {
            continue;
        }
        if (s->live > 0) {
            s->live--;
        }
        if (s->live == 0) { /* the game's sound ended: a one-shot plays out, a loop stops */
            ended[endedCount] = i;
            endedIndex[endedCount] = s->index;
            endedPeak[endedCount] = slotPeak(i);
            endedLoud[endedCount] = s->loudAll;
            endedRms[endedCount] = s->rmsHead > 0.f ? s->rmsHead
                                                    : sqrt(s->energy / (PARITY_MS * RATE / 1000.0));
            endedLearned[endedCount] = s->learned + s->measured;
            endedMatch[endedCount++] = s->match;
            releaseSlot(i, 0);
            s->wave = NULL;
        }
    }
    /* a sound not learned yet follows the game's loudness as both play (the first time it's heard). Both over the
       part heard so far: the game's (salPcTagRmsPeek) against what the remake's voices played in that time, not its
       whole wave's head (rmsHead, PARITY_MS): a hit or a jump is loudest at its start, so a whole head against the
       game's first 20 ms read the remake up to 12 dB low, and its first play came out boosted that much */
    for (i = 0; i < SLOTS; i++) {
        Slot* s = &sSlot[i];
        if (s->wave != NULL && s->started && !s->learned && s->heardAt >= 0 && s->entryVol > 0) {
            /* (entryVol 0: the game's own is silent, its measure another voice's: gameSilent) */
            const int game = salPcTagRmsPeek(i + 1);
            const unsigned window = PARITY_MS * RATE / 1000, el = sMixFrame - (unsigned)s->heardAt + 1;
            const double rms = sqrt(s->energy / (double)(el < window ? el : window));
            if (game >= PARITY_HEARD && el >= RATE / 50) { /* (20 ms of both) */
                s->match = matchFor(game, rms, slotPeak(i));
            }
        }
    }
    UNLOCK();
    for (i = 0; i < sStuckN; i++) {
        const char* nm = sStuck[i] >= 0 ? portPsndSfxName(sStuck[i]) : NULL;
        printf("[remake sfx] STUCK LOOP: %s plays on with no slot to stop it\n", nm != NULL ? nm : "?");
        portLogFlushSoon();
    }
    sStuckN = 0;
    for (i = 0; i < sGroupSaidN; i++) {
        const int g = sGroupSaid[i];
        printf("[remake sfx] group %s: volume %.3f, low-pass %.2f\n", rspGroupName(g), (double)sGroup[g][0],
               (double)sGroup[g][1]);
    }
    sGroupSaidN = 0;
    for (i = 0; i < endedCount; i++) {
        parityCheck(ended[i], endedIndex[i], endedPeak[i], endedRms[i], endedLoud[i], endedLearned[i], endedMatch[i], 0);
    }
    portRemakeMusicDuck(duck);
    /* (the final limiter: on with the remake's own sound, its effects or its music; off, the GameCube's mix is
       left exactly as it was) */
    __atomic_store_n(&sLimitOn, portRemakeSfxActive() || portRemakeMusicOn(), __ATOMIC_RELEASE);
    portRemakeSndEnvFrame(); /* (the remake's silences on its music: talks, houses, the pause, the roll mode) */
    /* the room's effect: the field's, or in a fight the remake's battle preset for Mario's rank */
    if (portRemakeSfxActive() && seqGetSeq() == SEQ_BATTLE) {
        portRemakeReverbBattle(pouchGetPtr()->rank);
    } else {
        portRemakeReverbRoom(!portRemakeSfxActive() || gp == NULL ? NULL : gp->currentMapName);
    }
    /* Rogueport's town stems follow the room and its house doors (they only matter while its music plays) */
    if (seqGetSeq() == SEQ_GAME) {
        /* (the curve the camera is on, or blending to). Only on the
         * field with the room's road loaded: the road work keeps its curve pointers past camUnLoadRoad and through a
         * fight, into map data since freed (the chapter 8 rematch: a read of freed memory) */
        const CameraEntry* cam = camGetPtr(CAMERA_3D);
        const CamRoadWork* road = (cam != NULL && (cam->flags & CAM_FLAG_ROAD_LOADED)) ? camRoadGetWorkPtr() : NULL;
        const CamRoadCurve* curve = road == NULL ? NULL : road->next.on ? road->next.cam : road->cur.cam;
        portRemakeMusicTownFrame(gp != NULL ? gp->currentMapName : NULL,
                                 (psndGetFlag() & PSND_FLAG_MUTE_DOOR_SFX) != 0,
                                 swStoryPeek() >= STORY_STG5_58_FAIR_WINDS, curve != NULL ? curve->name : NULL);
        {
            const MarioWork* mw = marioGetPtr();
            portRemakeMusicFortressFrame(gp != NULL ? gp->currentMapName : NULL,
                                         mw != NULL ? mw->position.y : 3000.f);
        }
    }
}

/* ---- The mix (audio thread) ---- */

/* The remake's aux bus 0: what its voices send to the room's effect (each its wave's send, after its volume), run
   through the effect and mixed back in wet (port/include/port/remake_reverb.h) */
#define AUX_FRAMES 1024
static float sAux[AUX_FRAMES * 2], sAuxB[AUX_FRAMES * 2]; /* (buses A and B) */

/* the mix so far, unrounded: the stages before this one, then the remake's voices and rooms over it; out of here
   through the remake's final limiter (port/remake_limiter.h: on while the remake's sound is) */
static float sAcc[AUX_FRAMES * 2];

static void addAux(unsigned frames) {
    unsigned n;
    for (n = 0; n < frames * 2; n++) {
        sAcc[n] += sAux[n];
    }
}

/* the loudest sample of w the voice is about to play this chunk (a sketch: from its place on, as many frames as
   it steps through) */
static float waveChunkPeak(const Voice* v, const Wave* w, unsigned frames) {
    unsigned p = (unsigned)v->pos, n = (unsigned)(frames * v->step) + 2u, k;
    int m = 0;
    for (k = 0; k < n; k++, p++) {
        if (w->loopEnd != 0 && p >= w->loopEnd) {
            p = w->loopStart;
        }
        if (p >= w->frames) {
            break;
        }
        {
            const int a = w->pcm[p * 2] < 0 ? -w->pcm[p * 2] : w->pcm[p * 2];
            const int b = w->pcm[p * 2 + 1] < 0 ? -w->pcm[p * 2 + 1] : w->pcm[p * 2 + 1];
            m = a > m ? a : m;
            m = b > m ? b : m;
        }
    }
    return (float)m;
}

/* the sum of squares (the louder side) of what the voice plays this chunk, counted from when its slot was first
   heard for PARITY_MS (the game's is measured the same way) */
static double waveChunkEnergy(const Voice* v, const Wave* w, unsigned frames, Slot* o) {
    unsigned p = (unsigned)v->pos, k;
    const unsigned window = PARITY_MS * RATE / 1000;
    double e = 0.0;
    for (k = 0; k < frames; k++, p++) {
        double a, b, m;
        if (w->loopEnd != 0 && p >= w->loopEnd) {
            p = w->loopStart;
        }
        if (p >= w->frames) {
            break;
        }
        a = w->pcm[p * 2];
        b = w->pcm[p * 2 + 1];
        m = a * a > b * b ? a * a : b * b;
        if (o->heardAt < 0 && m >= 4.0 / ((double)LEVEL * LEVEL)) {
            o->heardAt = (int)(sMixFrame + k);
        }
        if (o->heardAt >= 0 && sMixFrame + k - (unsigned)o->heardAt < window) {
            e += m;
        }
    }
    return e;
}

/* 1 when v sounds in this chunk, from its frame *from on: a layer's delay, or the stage before it, is over */
static int waited(Voice* v, unsigned frames, unsigned* from) {
    int i;
    if (v->wait == HELD) {
        for (i = 0; i < VOICES; i++) {
            if (sVoice[i].wave != NULL && sVoice[i].play == v->play && sVoice[i].l.stage < v->l.stage) {
                return 0;
            }
        }
        v->wait = (int)(v->l.delay * (RATE / 1000.f));
    }
    if (v->wait >= (int)frames) {
        v->wait -= (int)frames;
        v->wait += v->wait == 0; /* (0 is "started": next chunk's first frames) */
        return 0;
    }
    *from = (unsigned)v->wait;
    v->wait = 0;
    return 1;
}

/* another layer of v's sound that doesn't itself wait for the others' end still plays */
static int othersPlay(const Voice* v) {
    int i;
    for (i = 0; i < VOICES; i++) {
        if (&sVoice[i] != v && sVoice[i].wave != NULL && sVoice[i].play == v->play && !sVoice[i].l.repeat) {
            return 1;
        }
    }
    return 0;
}

static int panOf(const Voice* v) {
    const int p = v->pan + (int)lroundf(v->l.pan * 63.f);
    return p < 0 ? 0 : p > 127 ? 127 : p;
}

/* a swing's place BLOCK frames on: in a line to one random target after another, each over a random time */
static float swing(Voice* v, int k, const float row[4]) {
    if (v->swing[k].left <= 0) {
        const float ms = pitchDraw(row[2], row[3]), to = pitchDraw(row[0], row[1]);
        v->swing[k].left = ms > 1.f ? (int)ms : 1;
        v->swing[k].step = (to - v->swing[k].at) / (float)v->swing[k].left;
    }
    v->swing[k].left--;
    v->swing[k].at += v->swing[k].step;
    return v->swing[k].at;
}

/* v's gain at the end of the block that starts now, but for its volume and match */
static float shapeNow(Voice* v) {
    const RspLayer* l = &v->l;
    float g = l->mode[sBattle];
    if (l->envelopes > 0 && v->fade == 0) {
        v->env = envelopes(l, (float)(v->age + BLOCK) * (1000.f / RATE));
    }
    g *= v->env;
    if (l->group >= 0 && l->group < GROUPS) {
        g *= sGroup[l->group][0];
        if (l->group == sHouseGroup[0] || l->group == sHouseGroup[1]) {
            g *= portRemakeSndEnvHouseGain(l->group == sHouseGroup[1]);
        }
    }
    /* (talks, scenes, houses: port/remake_snd_env.h) */
    if (v->cat == PORT_MIX_AMBIENCE) {
        g *= portRemakeSndEnvAmbGain();
    } else if (l->option) {
        g *= portRemakeSndEnvSeGain();
    }
    if (v->held) {
        int held;
        g *= portRemakeSndEnvHeldGain(&held);
    }
    if (l->swingVolume[0] != 0.f || l->swingVolume[1] != 0.f) {
        g *= fmaxf(0.f, 1.f + swing(v, 0, l->swingVolume));
    }
    if (l->swingPitch[0] != 0.f || l->swingPitch[1] != 0.f) {
        v->bend = exp2f(swing(v, 1, l->swingPitch));
    }
    return g;
}

/* where the first block's line begins, against its end: an attack's start */
static float startLevel(const Voice* v) {
    const float at = envelopes(&v->l, 0.f);
    return v->env > 0.f ? at / v->env : 1.f;
}

/* the poles of v's low-pass this chunk (biquad's kind 0): p1 the one its wave was made with, p2 the one it should have
   now, with its group's amount and a play too close on the last added. */
static void muffleNow(Voice* v, float* p1, float* p2) {
    const float more = v->thin + (v->l.group >= 0 && v->l.group < GROUPS ? sGroup[v->l.group][1] : 0.f) +
                       (v->cat == PORT_MIX_AMBIENCE ? portRemakeSndEnvAmbLow() : 0.f); /* (Mario rolled up) */
    double was, now;
    if (more <= 0.f && !v->low) {
        return;
    }
    was = lowPassHz(v->l.muffle);
    now = lowPassHz(fminf(1.f, v->l.muffle + more));
    *p1 = was > 0.0 && was < RATE * 0.49 ? (float)-biquad(0, was, 1.0, RATE).a1 : 0.f;
    *p2 = now > 0.0 && now < RATE * 0.49 ? (float)-biquad(0, now, 1.0, RATE).a1 : 0.f;
    v->low = more <= 0.f ? 0 : v->low ? v->low : 1;
}

static void mixChunk(short* out, unsigned frames) {
    float gain[3];
    int i, any = 0;
    const int mono = salPcMono();
    unsigned n;
    gain[PORT_MIX_MUSIC] = 0.0f;
    gain[PORT_MIX_SFX] = LEVEL * portVolumeGain(*sMute[PORT_MIX_SFX] ? 0 : *sVol[PORT_MIX_SFX]);
    gain[PORT_MIX_AMBIENCE] = LEVEL * portVolumeGain(*sMute[PORT_MIX_AMBIENCE] ? 0 : *sVol[PORT_MIX_AMBIENCE]);
    memset(sAux, 0, sizeof(float) * 2u * frames);
    memset(sAuxB, 0, sizeof(float) * 2u * frames);
    for (n = 0; n < frames * 2; n++) {
        sAcc[n] = (float)out[n];
    }
    LOCK();
    for (i = 0; i < VOICES; i++) {
        any |= sVoice[i].wave != NULL;
    }
    if (!any) {
        UNLOCK();
        if (portRemakeReverbProcess(sAux, sAuxB, frames, RATE)) {
            addAux(frames); /* (the room still ringing) */
        }
        portRemakeLimit(sAcc, out, frames, __atomic_load_n(&sLimitOn, __ATOMIC_ACQUIRE), RATE);
        return;
    }
    for (i = 0; i < VOICES; i++) {
        Voice* v = &sVoice[i];
        const Wave* w = v->wave;
        float g, gl, gr, to = 0.f, by = 0.f, p1 = 0.f, p2 = 0.f;
        unsigned from = 0;
        if (w == NULL) {
            continue;
        }
        if (v->held) { /* (a menu up: down over one block, then it stays where it is) */
            int held;
            (void)portRemakeSndEnvHeldGain(&held);
            if (held && (v->wait != 0 || !v->shaped || v->shape < 0.0001f)) {
                continue;
            }
        }
        if (v->wait != 0 && !waited(v, frames, &from)) {
            continue;
        }
        {
            /* (its slot's loudest, as the game's is measured: before the sliders, the louder side) */
            /* (the volume on MusyX's curve, as the game's own voice gets it: a straight line had a step across the
               room or a sound turned down several dB over the game's, the more the quieter it was asked for) */
            const float whole = LEVEL * salPcVolCurve((float)v->vol / 127.0f);
            const float raw = whole * w->gain * v->l.volume * v->l.mode[sBattle];
            const float pk = waveChunkPeak(v, w, frames - from);
            if (v->owner >= 0 && sSlot[v->owner].serial == v->serial) {
                Slot* o = &sSlot[v->owner];
                if (raw * pk > o->peak) {
                    o->peak = raw * pk;
                }
                if (whole * o->refPeak > o->peakAll) {
                    o->peakAll = whole * o->refPeak;
                }
                if (whole * o->refRms > o->rmsHead) {
                    o->rmsHead = whole * o->refRms;
                }
                if (whole * o->loud > o->loudAll) {
                    o->loudAll = whole * o->loud;
                }
                o->energy += raw * raw * waveChunkEnergy(v, w, frames - from, o);
                /* a sound neither measured at the start nor learned yet (its first play here, the start's measure
                   missing): never louder than the game's own has peaked so far, silent until the game's is heard,
                   while its level is learned (portRemakeSfxFrame, from 20 ms of both). Unchecked, its whole attack
                   came out at the remake's level, up to 12 dB over the game's. (A game sound that is silent by its
                   entry, Mario's jump: the remake's at its own level) */
                if (!o->learned && o->entryVol > 0) {
                    const float game = (float)salPcTagPeakPeek(v->owner + 1);
                    const float most = o->peak > 0.f ? game / o->peak : 0.f;
                    if (v->match > most) {
                        v->match = most;
                    }
                }
            }
        }
        g = gain[v->cat == PORT_MIX_AMBIENCE ? PORT_MIX_AMBIENCE : PORT_MIX_SFX] * w->gain *
            salPcVolCurve((float)v->vol / 127.0f) * v->match * v->l.volume;
        /* pan 0..127, 64 centre: the game's own law (MusyX's: each side about 0.71 in the middle, 1 at its own side, 0
           at the other), over its middle (the level was matched there): a sound to one side leans as far as the
           game's own does. (The law here before, full on both sides in the middle, put a walker across the room a
           third as far to one side as the game puts it.) The game's Mono: no pan heard */
        if (mono) {
            gl = gr = g;
        } else {
            float pl, pr;
            salPcPanGains(panOf(v), &pl, &pr);
            gl = g * pl / 0.7079f;
            gr = g * pr / 0.7079f;
        }
        muffleNow(v, &p1, &p2);
        for (n = from; n < frames; n++) {
            unsigned p = (unsigned)v->pos;
            const float t = (float)(v->pos - p);
            unsigned q = p + 1;
            float l, r, f = 1.0f;
            if (((n - from) & (BLOCK - 1)) == 0) {
                /* (its envelopes, swings and its group's level: a straight line over each millisecond) */
                to = shapeNow(v);
                if (!v->shaped) {
                    v->shape = v->age == 0 && v->l.envelopes > 0 ? to * startLevel(v) : to;
                    v->shaped = 1;
                }
                by = (to - v->shape) / BLOCK;
                if (v->l.longest > 0.f && v->fade == 0 && (float)v->age >= v->l.longest * (RATE / 1000.f)) {
                    letGo(v, BLOCK * 2);
                }
            }
            if (w->loopEnd != 0 && q >= w->loopEnd) {
                q = w->loopStart;
            }
            if (p >= w->frames) {
                if (v->l.repeat && v->fade == 0 && othersPlay(v)) { /* (from its top as long as another layer plays) */
                    v->pos = 0.0;
                    continue;
                }
                v->wave = NULL;
                break;
            }
            if (q >= w->frames) {
                q = p;
            }
            l = w->pcm[p * 2] + (w->pcm[q * 2] - w->pcm[p * 2]) * t;
            r = w->pcm[p * 2 + 1] + (w->pcm[q * 2 + 1] - w->pcm[p * 2 + 1]) * t;
            if (v->low == 1) { /* (it starts from where the sound is) */
                v->x1[0] = v->y1[0] = l, v->x1[1] = v->y1[1] = r;
                v->low = 2;
            }
            if (v->low) { /* (the low-pass at p2 in place of the one at p1 that is in the wave already) */
                const float k = (1.f - p2) / (1.f - p1);
                const float yl = k * (l - p1 * v->x1[0]) + p2 * v->y1[0], yr = k * (r - p1 * v->x1[1]) + p2 * v->y1[1];
                v->x1[0] = l, v->x1[1] = r;
                v->y1[0] = l = yl, v->y1[1] = r = yr;
            }
            f = v->shape;
            v->shape += by;
            v->age++;
            if (v->fade > 0) {
                f *= (float)v->fade / v->fadeOf;
                if (--v->fade == 0) {
                    v->wave = NULL;
                }
            }
            {
                const float a = v->l.sendA >= 0.f ? v->l.sendA : w->send[0], b = v->l.sendB >= 0.f ? v->l.sendB : w->send[1];
                sAcc[n * 2] += l * gl * f;
                sAcc[n * 2 + 1] += r * gr * f;
                sAux[n * 2] += l * gl * f * a;
                sAux[n * 2 + 1] += r * gr * f * a;
                sAuxB[n * 2] += l * gl * f * b;
                sAuxB[n * 2 + 1] += r * gr * f * b;
            }
            if (v->wave == NULL) {
                break;
            }
            v->pos += v->step * v->bend;
            if (w->loopEnd != 0 && v->pos >= w->loopEnd) {
                v->pos -= (double)(w->loopEnd - w->loopStart);
            }
        }
        if (v->wave == NULL) {
            ((Wave*)w)->users--;
        }
    }
    UNLOCK();
    if (portRemakeReverbProcess(sAux, sAuxB, frames, RATE)) {
        addAux(frames);
    }
    portRemakeLimit(sAcc, out, frames, __atomic_load_n(&sLimitOn, __ATOMIC_ACQUIRE), RATE);
}

void portRemakeSfxMix(short* out, unsigned frames) {
    if (__atomic_load_n(&sOn, __ATOMIC_ACQUIRE) == NULL) {
        return; /* (nothing armed before the settings are declared) */
    }
    while (frames > 0) {
        const unsigned n = frames < AUX_FRAMES ? frames : AUX_FRAMES;
        mixChunk(out, n);
        sMixFrame += n;
        out += n * 2;
        frames -= n;
    }
}
