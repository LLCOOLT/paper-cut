/* Who's speaking (port/include/port/who_speaks.h): the speaker's name tag on a speech balloon. Plain C, every build.
 * The names are the game's own where it has one (a battle unit's, the partners', its enemies' Tattle names for the
 * story's people of that kind), else Paper Cut's few (Peach, Luigi, Pianta, Puni), translated. The base game's people
 * with names of their own (Podley, Don Pianta, the Punies, the fighters, the passengers...) and when the player has
 * heard each: who_speaks_people_pc.c. */
#include "port/open_world.h"
#include "port/who_speaks.h"
#include "port/who_speaks_people.h"
#include "port/discover.h"
#include "port/members.h"
#include "port/platform.h"
#include "port/settings.h"
#include "port/spm.h"
#include "port/superluigi.h"
#include "port/text_language.h"
#include "port/tr.h"
#include "port/translations.h"
#include "port/ui_kit.h"
#include "port/hud.h"
#include "port/view.h"
#include "battle/battle.h"
#include "battle/battle_unit.h"
#include "driver/animdrv.h"
#include "driver/camdrv.h"
#include "driver/msgdrv.h"
#include "driver/npcdrv.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "driver/windowdrv.h"
#include "manager/fontmgr.h"
#include "mario/mario.h"
#include "mario/mario_party.h"
#include "mario/mario_pouch.h"
#include "mario/mariost.h"
#include "party.h"
#include "version.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

const char* msgSearch(const char* tag);

/* a model's name prefix (its first animation group) and the speaker's name: the game's message tag for it, else
 * English (portTrGame); the longer prefix of two alike first */
static const struct {
    const char* prefix;
    const char* tag;
    const char* english;
} kNames[] = {
    {"c_kinopiko", NULL, "Toad"}, /* Toads (the battle actors' tags have no text in the field) */
    {"c_kinopio", NULL, "Toad"},
    {"c_gshop_", NULL, "Toad"}, /* the shop and inn clerks (Rogueport's innkeeper) */
    {"c_kuribo", "btl_un_kuriboo", NULL},  /* Goombas */
    {"c_kuri_kn", "btl_un_kuriboo", NULL}, /* (Bowser's interludes' Goombas) */
    {"c_nokonoko", "btl_un_nokonoko", NULL}, /* Koopas */
    {"c_nokoson", "btl_un_nokonoko", NULL},  /* (Petalburg's mayor, Koops's father and Koopie Koo: who_speaks_people_pc.c */
    {"c_nokopapa", "btl_un_nokonoko", NULL}, /*  names them once heard) */
    {"c_nokorin", "btl_un_nokonoko", NULL},
    {"c_nokoteki", "btl_un_nokonoko", NULL},
    {"c_touginoko", "btl_un_nokonoko_fighter", NULL}, /* (the Glitz Pit's KP Koopas: King K...) */
    {"c_uranoko", "btl_un_ura_noko", NULL},           /* (Shellshock) */
    {"c_jpiko", NULL, "Toad"},     /* (the lessons' Toadette, c_jpiko_p: Rogueport's plaza) */
    {"c_kokinopio", NULL, "Toad"}, /* (the young Toads) */
    {"c_kino_ji", NULL, "Toad"},   /* (the old one: Toadsworth once heard) */
    {"c_kinodebu", NULL, "Toad"},  /* (the Excess Express's Heff T., Zip Toad and Toodles, Keelhaul Key's sailors: */
    {"c_haiyu", NULL, "Toad"},     /*  who_speaks_people_pc.c names those with names once heard) */
    {"c_rose", NULL, "Toad"},
    {"c_suifu_k", NULL, "Toad"},
    {"c_boro_k", NULL, "Toad"},
    {"c_odo_k", NULL, "Toad"},
    {"c_megane", NULL, "Toad"},
    {"c_pkr", "btl_un_christine", NULL},   /* Goombella */
    {"c_pnk", "btl_un_nokotarou", NULL},   /* Koops */
    {"c_windy", "btl_un_clauda", NULL},    /* Flurrie */
    {"c_vivian", "btl_un_vivian", NULL},
    {"c_tyutyu", "btl_un_chuchurina", NULL}, /* Ms. Mowz (c_tyutyu_t too: her model in the badge shop's scenes) */
    {"c_bomt_n", "btl_un_bomhei", NULL},   /* (Bobbery: a Bob-omb until named, who_speaks_people_pc.c) */
    {"c_bom_n", "btl_un_bomhei", NULL},    /* Bob-ombs */
    {"c_bom_deb", "btl_un_bomhei", NULL},  /* (the people Bob-ombs of their own models: Lucky, the Glitz Pit's Master */
    {"c_bomhey", "btl_un_bomhei", NULL},   /*  Crash, Fahr Outpost's mayor, General White and villagers, the sailors and */
    {"c_bomson", "btl_un_bomhei", NULL},   /*  Pa-Patch, Goldbob, Sylvia and Bub) */
    {"c_bwhite", "btl_un_bomhei", NULL},
    {"c_hito_b", "btl_un_bomhei", NULL},
    {"c_suifu_b", "btl_un_bomhei", NULL},
    {"c_gara", "btl_un_bomhei", NULL},
    {"c_papab", "btl_un_bomhei", NULL},
    {"c_mamab", "btl_un_bomhei", NULL},
    {"c_konari", "btl_un_bomhei", NULL},
    {"c_heavy", "btl_un_heavy_bom", NULL},
    {"c_teresa", "btl_un_teresa", NULL},   /* Boos */
    {"c_bteresa", "btl_un_teresa", NULL},  /* (Lahla and Peeka) */
    {"c_atmic_trs", "btl_un_atmic_teresa", NULL},
    {"c_q_kage", "btl_un_shadow_queen", NULL},
    {"c_hkoopa", "btl_un_koopa", NULL},    /* (Bowser in his clown car) */
    {"c_b_peach", NULL, NULL},             /* (the Shadow Queen's Peach: the scene names her itself) */
    {"c_peach", NULL, "Peach"},
    {"c_koopa", "btl_un_koopa", NULL},     /* Bowser */
    {"c_luigi", NULL, "Luigi"},
    {"c_frankli", "btl_un_frankli", NULL}, /* Professor Frankly (his battle model) */
    {"c_kuri_h", "btl_un_frankli", NULL},  /* (his field model: Rogueport, the Palace) */
    {"c_marco", NULL, "Flavio"},           /* (storyName: the game text's name for him) */
    {"c_pguide", NULL, "Punio"},           /* (not c_psister, his sister) */
    {"c_gans", NULL, "Grubba"},            /* (the Glitz Pit's people: storyName) */
    {"c_m_gansu", "btl_un_macho_gance", NULL}, /* (Macho Grubba: not c_m_'s Pianta) */
    {"c_ksikowa", NULL, "Jolene"},
    {"c_bred_h", "btl_un_champion", NULL}, /* Rawk Hawk */
    {"c_report", NULL, "Reporter"},        /* (Glitzville's, and the photo jobs' reporter) */
    {"c_k_chof", NULL, "Prince Mush"},
    {"c_koburon", NULL, "Whacka"},
    {"c_botta", NULL, "Charlieton"},
    {"c_cook", NULL, "Zess T."},
    {"c_deale", NULL, "Merlon"},
    {"c_kanbu", "btl_un_kanbu1", NULL},    /* Lord Crump */
    {"c_majyorin", "btl_un_majolyne1", NULL},
    {"c_maririn", "btl_un_marilyn1", NULL},
    {"c_kamek_bb", "btl_un_kamec_obaba", NULL}, /* Kammy Koopa */
    {"c_kamek_be", "btl_un_kamec_obaba", NULL}, /* (her Bowser-interlude model) */
    {"c_kamek", "btl_un_kamec", NULL},
    {"c_gonbaba_b", "btl_un_bunbaba", NULL}, /* Gloomtail (not his sister's name: her model's prefix is his) */
    {"c_gonbaba_z", "btl_un_zonbaba", NULL}, /* Bonetail */
    {"c_gonbaba", "btl_un_gonbaba", NULL}, /* Hooktail */
    {"c_ranpel", "btl_un_rampell", NULL},  /* Doopliss */
    {"c_korutesu", "btl_un_cortez", NULL},
    {"c_gesso", "btl_un_gesso", NULL},     /* Blooper */
    {"c_puni", NULL, "Puni"},
    {"c_prival", NULL, "Puni"},  /* (Puniper, Petuni, Pungry and the Mover, Pungent, the elder: Punies until heard) */
    {"c_psister", NULL, "Puni"},
    {"c_pjoho", NULL, "Puni"},
    {"c_pshop", NULL, "Puni"},
    {"c_psoncho", NULL, "Puni"},
    {"c_jugem", "btl_un_jyugem", NULL},    /* Lakitus */
    {"c_wanwan", "btl_un_wanwan", NULL},
    {"c_karon_g", "btl_un_honenoko", NULL}, /* (Dull Bones) */
    {"c_karon_r", "btl_un_red_honenoko", NULL},
    {"c_karon_b", "btl_un_black_karon", NULL},
    {"c_karon", "btl_un_karon", NULL},
    {"c_sanbo", "btl_un_sambo", NULL},
    {"c_togedaruma", "btl_un_togedaruma", NULL},
    {"c_basabasa", "btl_un_basabasa", NULL},
    {"c_pakflwr", "btl_un_pakkun_flower", NULL},
    {"c_borodo_g", "btl_un_borodo_king", NULL}, /* (Bandy Andy) */
    {"c_borodo", "btl_un_borodo", NULL},   /* Bandits */
    /* the enemies the story has talk (Bowser's interludes', the Glitz Pit's fighters, Keelhaul Key's Embers...) */
    {"c_burosu_h", "btl_un_hammer_bros", NULL},
    {"c_togenoko_b", "btl_un_togenoko_ace", NULL},
    {"c_togenoko", "btl_un_togenoko", NULL},
    {"c_met_h", "btl_un_togemet", NULL},
    {"c_met", "btl_un_met", NULL},
    {"c_geso_kn", "btl_un_gesso", NULL},
    {"c_chorobon_k", "btl_un_gold_chorobon", NULL},
    {"c_chorobon_f", "btl_un_flower_chorobon", NULL},
    {"c_chorobon_g", "btl_un_green_chorobon", NULL},
    {"c_chorobon", "btl_un_chorobon", NULL},
    {"c_elmos", "btl_un_hermos", NULL},
    {"c_bubble", "btl_un_bubble", NULL},
    {"c_hannya_n", "btl_un_hinnya", NULL},
    {"c_hannya_t", "btl_un_hennya", NULL},
    {"c_hannya", "btl_un_hannya", NULL},
    {"c_kmoon_wb", "btl_un_dokugassun", NULL},
    {"c_kmoon_b", "btl_un_bllizard", NULL},
    {"c_kmoon_g", NULL, NULL},
    {"c_kmoon", "btl_un_kurokumorn", NULL},
    {"c_sinnosuke_h", "btl_un_hyper_sinnosuke", NULL}, /* (Cleftor) */
    {"c_sinnosuke", "btl_un_sinnosuke", NULL},
    {"c_sinemon_a", "btl_un_iron_sinemon", NULL}, /* (the Iron Adonis twins) */
    {"c_sinemon_m", "btl_un_iron_sinemon", NULL},
    {"c_sinemon_h", "btl_un_hyper_sinemon", NULL},
    {"c_sinemon_w", "btl_un_monochrome_sinemon", NULL},
    {"c_sinemon", "btl_un_sinemon", NULL},
    {"c_paid_b", NULL, NULL},
    {"c_paid", "btl_un_piders", NULL},
    {"c_phantom", "btl_un_phantom", NULL},
    {"c_cyuru", "btl_un_basabasa_chururu", NULL},
    {"c_maho_b", "btl_un_mahorn", NULL},
    {"c_baria_z", "btl_un_barriern_z", NULL},
    {"c_baria_c", "btl_un_barriern_custom", NULL},
    {"c_baria", "btl_un_barriern", NULL},
    {"c_killtai_g", "btl_un_super_killer_cannon", NULL},
    {"c_killtai", "btl_un_killer_cannon", NULL},
    {"c_kilr_g", "btl_un_super_killer", NULL},
    {"c_kilr", "btl_un_killer", NULL},
    {"c_pansy", "btl_un_pansy", NULL},
    {"c_zako", "btl_un_gundan_zako", NULL}, /* X-Nauts */
    {"c_babyyoshi", NULL, NULL},           /* (Yoshi: the name he was given, below) */
    {"c_yoshi", "btl_un_yoshi", NULL},
    {"c_mario", "btl_un_mario", NULL},
    {"c_m_", NULL, "Pianta"},
};

/* Names the player hasn't heard yet: until the game names someone, the tag is the game's own "?????" (btl_un_hatena,
 * the name its Tattle Log and first Doopliss fight give the unnamed, in each language). Named once the story is at
 * storyFrom (set after the naming scene, so a loaded save knows) or, inside that scene, once the line that names
 * them (revealTag, or one of its variants: "_kur"...) has shown. From the scripts (rels/), in every language:
 *   Doopliss: the story's own test (win_log.c, win_root.c: his Tattle Log name), the name guessed in gra_00;
 *   Goombella: "My name's Goombella" (gor_01); her lines in the prologue's alley and her first party lines before it;
 *   Lord Crump: an X-Naut's "As you command, Lord Crump!" (gor_00), after his first two lines;
 *   Prof. Frankly: Goombella's "Professor Frankly!" (gor_02);
 *   Koops: "M-My name's... Koops." (nok_01), after his first line;
 *   Ms. Mowz: "Why, I'm Ms. Mowz, the globe-trotting thief!" (gon_12, Hooktail Castle), after her first line (the
 *     story is at STORY_STG1_15_MS_MOWZ as the scene starts; the castle's key chest after it moves it on);
 *   the Shadow Sirens: Grodus's "Still your tongue, Beldam." and Beldam's "Marilyn! Vivian! Come!" (aji_10,
 *     Peach's first interlude, their first scene);
 *   Gloomtail: "For I am Gloomtail!" (las_26), after the three lines where he's taken for Hooktail. */
static const struct {
    const char* prefix;
    int storyFrom;
    const char* revealTag;
} kReveals[] = {
    {"c_ranpel", STORY_STG4_14_NAME_GUESSING, NULL},
    {"c_pkr", STORY_STG0_07_GOOMBELLA_JOINS, "mac_0_035"},
    {"c_kanbu", STORY_STG0_04_GOOMBELLA_ASSAULTED, "mac_0_020"},
    {"c_frankli", STORY_STG0_09_PROF_FRANKLY, "mac_0_066"},
    {"c_kuri_h", STORY_STG0_09_PROF_FRANKLY, "mac_0_066"},
    {"c_pnk", STORY_STG1_03_PETALBURG_GATEKEEPER, "stg1_nok_30"},
    {"c_tyutyu", STORY_STG1_15_01_KEY_3, "stg1_gon_18_04"},
    {"c_majyorin", STORY_STG1_18_PEACH_CAUGHT, "peach_aji_27"},
    {"c_maririn", STORY_STG1_18_PEACH_CAUGHT, "peach_aji_31"},
    {"c_vivian", STORY_STG1_18_PEACH_CAUGHT, "peach_aji_31"},
    {"c_gonbaba_b", STORY_STG8_04_GLOOMTAIL, "stg8_las_48"},
};
#define REVEAL_COUNT ((int)(sizeof(kReveals) / sizeof(kReveals[0])))
static unsigned sRevealSeen; /* (bit i: kReveals[i]'s naming line has shown this play) */
static int sRevealStory;

static int gameTextLang(void);

/* Own names ("who_speaks_names", in Who's speaking's panel: port/settings/features/who_speaks_names.cpp): 1 From the
 * start, everyone the game names has that name on their first line; 0 Once met, the default, only once it's said */
static int namesFromStart(void) {
    static int sLogged = -1;
    const int* v = portSettingsDeclare("who_speaks_names", 0, 0, 1);
    const int on = v != NULL && *v == 1;
    if (sLogged != on) {
        sLogged = on;
        printf("[speaker] own names %s\n", on ? "from the start" : "once met"); /* (tests read it) */
        fflush(stdout);
    }
    return on;
}

static int storyNow(void) {
    return swStoryPeek(); /* (GSW(0) read without swByteGet's side effects) */
}

/* a balloon's message tag: a naming line marks who it names as named; a new line's text, the people it names
 * (who_speaks_people_pc.c) */
static void noteRevealLine(const char* tag) {
    static char sLastTag[64];
    int i;
    const int story = storyNow();
    if (story < sRevealStory && !portOpenOn()) { /* (an open-world file's changes with the room) */
        sRevealSeen = 0; /* (an earlier save loaded: what was heard after it is unheard) */
        sLastTag[0] = '\0';
    }
    sRevealStory = story;
    /* (a literal line, evt_msg_print's MSG_PRINT_DIRECT, has "DIRECT" for its tag: nothing to look up. Searched,
       it logged "[msg] missing 'DIRECT'" and fed the game's "No messages" text in as the line heard: Charlieton's
       price in the Pit, made with evt_msg_fmt_str) */
    if (tag == NULL || strcmp(tag, "DIRECT") == 0) {
        return;
    }
    if (strncmp(sLastTag, tag, sizeof(sLastTag) - 1) != 0) {
        snprintf(sLastTag, sizeof(sLastTag), "%s", tag);
        portWhoPeopleHeard(msgSearch(tag), gameTextLang());
    }
    for (i = 0; i < REVEAL_COUNT; i++) {
        const char* r = kReveals[i].revealTag;
        const size_t n = r != NULL ? strlen(r) : 0;
        if (n != 0 && strncmp(tag, r, n) == 0 && (tag[n] == '\0' || tag[n] == '_')) {
            sRevealSeen |= 1u << i;
        }
    }
}

/* the name for a model (prefix match, kReveals) as the player knows it now: name, or the game's "?????" */
static const char* asKnown(const char* model, const char* name) {
    int i;
    if (model == NULL || name == NULL) {
        return name;
    }
    for (i = 0; i < REVEAL_COUNT; i++) {
        const size_t n = strlen(kReveals[i].prefix);
        if (strncmp(model, kReveals[i].prefix, n) != 0) {
            continue;
        }
        if (namesFromStart() || portStoryReached(kReveals[i].storyFrom) || (sRevealSeen & (1u << i))) {
            return name;
        }
        return msgSearch("btl_un_hatena");
    }
    return name;
}

/* the game's text for tag, or NULL where the release has none (msgSearch's "No messages": what it gives NULL) */
static const char* msgOrNull(const char* tag) {
    const char* s = msgSearch(tag);
    return s != NULL && s != msgSearch(NULL) ? s : NULL;
}

/* the member (party.h's PartyMember) in a party slot (marioGetPartyId's, marioGetExtraPartyId's: a slot of
 * partyPtrTbl, never a member), 0 none. (The slot read as the member named every follower in slot 1 Goombella,
 * name_party0: Flavio, Punio, Frankly... and the partner, in slot 0, no one.) */
static int memberInSlot(int slot) {
    const PartyEntry* party = partyGetPtr(slot);
    return party != NULL ? (int)party->currentMemberId : 0;
}

/* the language of the game's text (not the menus'): 0 English, 1 German, 2 French, 3 Spanish, 4 Italian, 5 Japanese;
 * -1 the player's own translation (port/include/port/translations.h) or another. The JP release's Japanese; the
 * European release's chosen one (gp->language: 0 Japanese, 1 English .. 5 Italian); the US release's English, or the
 * European disc's language it shows (port/include/port/text_language.h) */
static int gameTextLang(void) {
    if (portTranslationActive() != NULL) {
        return -1;
    }
#if VERSION < VERSION_US
    return 5;
#elif VERSION >= VERSION_DEMO_EU
    {
        static const int kLang[6] = {5, 0, 1, 2, 3, 4};
        return gp != NULL && gp->language >= 0 && gp->language < 6 ? kLang[gp->language] : 0;
    }
#else
    {
        const char* dir = portTextLanguageDir();
        if (dir == NULL) {
            return 0;
        }
        return !strcmp(dir, "DE") ? 1 : !strcmp(dir, "FR") ? 2 : !strcmp(dir, "SP") ? 3 : !strcmp(dir, "IT") ? 4 : -1;
    }
#endif
}

/* names the game's text gives people its tables don't name (no battle unit: Flavio's, btl_un_marco, has no text on
 * any disc), as its messages call them in each of its languages (the European disc's msg/<lang>; Japanese the
 * model's name, マルコ, and プニオ); for another language Paper Cut's own (portTrGame) */
static const char* storyName(const char* english) {
    static const struct {
        const char* english;
        const char* names[6]; /* en, de, fr, es, it (Latin-1 as the discs'), ja (UTF-8: made Shift-JIS) */
    } kStory[] = {
        {"Flavio", {"Flavio", "Korsario", "Marco", "Marco", "Marco", "\xE3\x83\x9E\xE3\x83\xAB\xE3\x82\xB3"}},
        {"Punio", {"Punio", "Bubulio", "Pounio", "Puniel", "Fufo", "\xE3\x83\x97\xE3\x83\x8B\xE3\x82\xAA"}},
        /* (the Glitz Pit's: "Grubba and Jolene", tou_04's stg3_tou_hushigi_list_7; Jolene as the Trouble Center's
           client, irai_client_13, and as Goombella calls her, stg3_tou_473_03_kur) */
        {"Grubba", {"Grubba", "Clubbone", "Gangs", "Leonardo", "Ganz", "\xE3\x82\xAC\xE3\x83\xB3\xE3\x82\xB9"}},
        {"Jolene",
         {"Jolene", "Toadskova", "C\xE9no T", "T. Lisa", "Signorina von Fungen",
          "\xE3\x82\xAD\xE3\x83\x8E\xE3\x82\xB7\xE3\x82\xB3\xE3\x83\xAF"}},
        /* (tou_02's Tattle of him: "a local reporter", "Sportreporter", "journaliste sportif", "periodista", "reporter";
           his NPC's name, レポーター) */
        {"Reporter",
         {"Reporter", "Reporter", "Journaliste", "Periodista", "Reporter",
          "\xE3\x83\xAC\xE3\x83\x9D\xE3\x83\xBC\xE3\x82\xBF\xE3\x83\xBC"}},
        /* (the key-item lessons' teacher: "I'm Toadette!" in every language's lesson text, mri_10's
           lecture_s_boots_04: T. Tanja in German, T. Ana in Spanish; her model's name in Japanese) */
        {"Toadette",
         {"Toadette", "T. Tanja", "Toadette", "T. Ana", "Toadette", "\xE3\x82\xAD\xE3\x83\x8E\xE3\x83\x94\xE3\x82\xB3"}},
        /* the people who call themselves by their job ("I'm a Mover", "I'm a freelance cameraman", "I'm a novelist": jon's
           msg_jon_mover, tou_02's stg3_npc_02_04_01, usu_01's stg4_usu_84), in each language's own line; the Spanish
           Mover is the guide of his Tattle (his line there never says it) */
        {"Mover",
         {"Mover", "Verschicker", "Passeur", "Gu\xED" "a", "Cinetrasportatore",
          "\xE3\x81\x84\xE3\x81\xA9\xE3\x81\x86\xE5\xB1\x8B"}},
        {"Cameraman",
         {"Cameraman", "Fotograf", "Reporter", "Fot\xF3" "grafo", "Fotografo",
          "\xE3\x82\xAB\xE3\x83\xA1\xE3\x83\xA9\xE3\x83\x9E\xE3\x83\xB3"}},
        {"Novelist",
         {"Novelist", "Schriftsteller", "Romancier", "Novelista", "Scrittore",
          "\xE5\xB0\x8F\xE8\xAA\xAC\xE5\xAE\xB6"}},
        /* (aji_04's stg7_aji_15, the quiz's first row) */
        {"Prince Mush",
         {"Prince Mush", "Dark Toadster", "Dark Toadster", "T. Rex", "Re Mush",
          "\xE3\x83\x97\xE3\x83\xAA\xE3\x83\xB3\xE3\x82\xB9\xE3\x83\xBB\xE3\x83\x9E\xE3\x83\x83\xE3\x82\xB7\xE3\x83\xA5"}},
        /* ("I'm Whacka!", muj_00's koburon_01) */
        {"Whacka", {"Whacka", "Whacka", "Whacka", "Guaka", "Whacka", "\xE3\x82\xB3\xE3\x83\x96\xE3\x83\xAD\xE3\x83\xB3"}},
        /* (Goombella's Tattle of him, gor_01) */
        {"Charlieton",
         {"Charlieton", "Ramschnik", "Roubla\xEF", "Ahmed", "Tel-arub", "\xE3\x83\x80\xE3\x83\x9E\xE3\x82\xB9"}},
        /* (the Trouble Center's client, gor_02's irai_client_18) */
        {"Zess T.",
         {"Zess T.", "Racle T.", "Marie-T", "T. Nancy", "Chef Champignon", "\xE3\x83\x8A\xE3\x83\xB3\xE3\x82\xB7\xE3\x83\xBC"}},
        /* (his own welcome, gor_02's powerup_00_01) */
        {"Merlon",
         {"Merlon", "Merlon", "Merlon", "Merl\xF3n", "Merlocchio", "\xE3\x83\x87\xE3\x82\xA2\xE3\x83\xBC\xE3\x83\xAB"}},
    };
    static char sJa[sizeof(kStory) / sizeof(kStory[0])][32];
    const int lang = gameTextLang();
    size_t i;
    for (i = 0; i < sizeof(kStory) / sizeof(kStory[0]); i++) {
        if (strcmp(kStory[i].english, english) != 0) {
            continue;
        }
        if (lang == 5) {
            portTextSjis(kStory[i].names[5], sJa[i], sizeof(sJa[i]));
            return sJa[i][0] != '\0' ? sJa[i] : portTrGame(english);
        }
        return lang >= 0 ? kStory[i].names[lang] : portTrGame(english);
    }
    return portTrGame(english);
}

/* the partners' names (party.h's ids 1-7): the game's party list's */
static const char* partnerName(int id) {
    static const char* const kTag[8] = {NULL,           "name_party0", "name_party1", "name_party2",
                                        NULL,           "name_party4", "name_party5", "name_party6"};
    if (id == PARTY_MEMBER_YOSHI || id == PARTY_MEMBER_YOSHI_FOLLOWER) {
        return pouchGetYoshiName();
    }
    if (id >= PARTY_MEMBER_GOOMBELLA_FOLLOWER && id <= PARTY_MEMBER_MS_MOWZ_FOLLOWER) {
        id -= PARTY_MEMBER_GOOMBELLA_FOLLOWER - PARTY_MEMBER_GOOMBELLA;
    }
    if (id == PARTY_MEMBER_FRANKLY) {
        return msgSearch("btl_un_frankli");
    }
    return id >= 1 && id <= 7 && kTag[id] != NULL ? msgSearch(kTag[id]) : NULL;
}

/* the one in the party's place now as the tag names it: a Paper Mario 64 partner, a Pixl or one of Luigi's partners
 * worn there (the Partner wheel's pick: the host's model is never what shows), else the partner itself */
static const char* partyName(int id, const char** from) {
    const int look = id >= 1 && id <= 7 ? portPartnerLookNow(id) : 0;
    int m = 0;
    if (look > PORT_LOOK_LUIGI && look - PORT_LOOK_LUIGI < PORT_SL_FRIENDS) {
        m = portMemberOfLuigi(look - PORT_LOOK_LUIGI);
    } else if (look > PORT_LOOK_PIXL && look - PORT_LOOK_PIXL <= PORT_SPM_PIXLS) {
        m = portMemberOfPixl(look - PORT_LOOK_PIXL);
    } else if (look > 0 && look < PORT_LOOK_PIXL) {
        m = portMemberOfPm64(look);
    }
    if (m > 7) {
        *from = "party (worn)";
        return portMemberGameName(m);
    }
    return partnerName(id);
}

/* the story's follower (a member in the follower's slot, "extparty") as the tag names it: a partner walking along
 * before joining (Goombella, Koops, Bobbery, Vivian, Ms. Mowz: as the player knows them), Flavio, Punio (storyName),
 * Professor Frankly, Gus (the Craw); the Yoshi egg none */
static const char* followerName(int id, const char** from) {
    static const char* const kModel[8] = {NULL, "c_pkr", "c_pnk", NULL, NULL, NULL, "c_vivian", NULL};
    static char sFrom[24];
    const int partner = id >= PARTY_MEMBER_GOOMBELLA_FOLLOWER && id <= PARTY_MEMBER_MS_MOWZ_FOLLOWER
                            ? id - (PARTY_MEMBER_GOOMBELLA_FOLLOWER - PARTY_MEMBER_GOOMBELLA)
                            : id;
    snprintf(sFrom, sizeof(sFrom), "follower %d", id);
    *from = sFrom;
    if (partner >= PARTY_MEMBER_GOOMBELLA && partner <= PARTY_MEMBER_MS_MOWZ) {
        return asKnown(kModel[partner], partnerName(partner));
    }
    switch (id) {
        case PARTY_MEMBER_FLAVIO:
            return storyName("Flavio");
        case PARTY_MEMBER_PUNIO:
            return storyName("Punio");
        case PARTY_MEMBER_FRANKLY:
            return asKnown("c_frankli", msgOrNull("btl_un_frankli"));
        case PARTY_MEMBER_CRAW:
            return msgOrNull("btl_un_monban");
        default:
            return NULL; /* (the Yoshi egg, and none) */
    }
}

/* Paper Cut's own NPCs drawn as someone their model isn't: each spawner's namer (who_speaks.h) */
static PortWhoSpeaksNamer sNamers[16];
static int sNamerCount;

void portWhoSpeaksAddNamer(PortWhoSpeaksNamer namer) {
    int i;
    for (i = 0; i < sNamerCount; i++) {
        if (sNamers[i] == namer) {
            return;
        }
    }
    if (namer != NULL && sNamerCount < (int)(sizeof(sNamers) / sizeof(sNamers[0]))) {
        sNamers[sNamerCount++] = namer;
    }
}

/* Paper Cut's own people who have a name of their own, by the NPC's name (their spawner's, "pc_..."): the English
 * name, in the game's text language through storyName. The plaza's Toadette is the lessons' teacher come back. */
static const struct {
    const char* npc;
    const char* english;
} kOwnNames[] = {
    {"pc_plaza_piko", "Toadette"},
    {"pc_pit_mover", "Mover"}, /* (the Pit's Mover by its entrance, pit_whacka_aurora.c) */
};

/* the NPC named npcName by its spawner: its name (game encoding), "" for no tag; NULL: not one of Paper Cut's stand-ins
 * (its model names it). The other games' people on a Toad's model (pc_pm64_ Paper Mario 64's, pc_spmb_ Super Paper
 * Mario's bosses, pc_ssb_ Sticker Star's) no namer knows get no tag: never the Toad underneath. */
static const char* ownName(const char* npcName) {
    int i;
    if (npcName == NULL || strncmp(npcName, "pc_", 3) != 0) {
        return NULL;
    }
    for (i = 0; i < (int)(sizeof(kOwnNames) / sizeof(kOwnNames[0])); i++) {
        if (strcmp(npcName, kOwnNames[i].npc) == 0) {
            return storyName(kOwnNames[i].english);
        }
    }
    for (i = 0; i < sNamerCount; i++) {
        const char* name = sNamers[i](npcName);
        if (name != NULL) {
            return name;
        }
    }
    if (strncmp(npcName, "pc_pm64_", 8) == 0 || strncmp(npcName, "pc_spmb_", 8) == 0 ||
        strncmp(npcName, "pc_ssb_", 7) == 0) {
        return "";
    }
    return NULL;
}

/* NPCs who are known by their job, by the map's name for them (Shift-JIS) and the map (prefix, NULL any): the Pit's
 * mover (every floor, before and after the ending: all his 移動屋), the second cameraman of the Glitz Pit's lobby, the
 * Twilight Town novelist. The title is in their own lines, so it is no secret: shown from their first line, whatever
 * Own names is set to. */
static const struct {
    const char* npc;
    const char* map;
    const char* english;
} kRoles[] = {
    {"\x88\xDA\x93\xAE\x89\xAE", NULL, "Mover"},
    {"\x83\x4A\x83\x81\x83\x89\x83\x7D\x83\x93\x82\x51", "tou_02", "Cameraman"},
    {"\x91\xBA\x90\x6C\x82\x65", "usu_01", "Novelist"},
};

/* the names an NPC's model goes by, in the order tried: its model file's ("c_kinopio"), its tribe's, its first
 * animation group's (Rogueport's innkeeper's is "pPlane9", her file c_gshop_w); NULL where it has none */
static void npcModels(NpcEntry* npc, const char* out[3]) {
    out[0] = out[1] = out[2] = NULL;
    if (npc == NULL) {
        return;
    }
    if (npc->poseId >= 0) {
        const AnimationPoseData* data = animPoseGetAnimBaseDataPtr(npc->poseId);
        out[0] = data != NULL ? data->fileName : NULL;
        out[2] = animPoseGetGroupName(npc->poseId, 0);
    }
    if (npc->tribe != NULL) {
        out[1] = npc->tribe->modelName;
    }
}

/* who says the window's text: the name (game encoding), and what it came from (for the log); NULL: no one known */
static const char* npcNameOf(NpcEntry* npc, const char** from, int quiet);

static const char* speakerOf(const MsgWinData* d, const char** from) {
    *from = "";
    if (d->flags & MSG_WIN_FLAG_BATTLE_UNIT) {
        BattleUnit* unit = _battleWorkPointer != NULL ? BattleGetUnitPtr(_battleWorkPointer, d->unitId) : NULL;
        BattleUnitPart* part = unit != NULL ? BtlUnit_GetPartsPtr(unit, 1) : NULL;
        *from = "battle unit";
        if (unit == NULL || part == NULL || part->partName == NULL) {
            return NULL;
        }
        if (unit->currentKind == UNIT_DOOPLISS_CHAPTER4_INVINCIBLE || unit->currentKind == UNIT_DOOPLISS_CHAPTER4_FIGHT2) {
            /* Doopliss in Mario's body (Twilight Trail, and the steeple's second fight): the one he's passing as, as
               the field's fake Mario is (the game's own names, "?????" and Doopliss, would give him away) */
            *from = "battle unit (Doopliss as Mario)";
            return msgSearch("btl_un_mario");
        }
        if (strcmp(part->partName, "btl_un_hatena") == 0 && part->kindPartParams != NULL &&
            part->kindPartParams->modelName != NULL && strncmp(part->kindPartParams->modelName, "c_ranpel", 8) == 0 &&
            namesFromStart()) {
            /* (Doopliss's first fight, the game's "?????" on him: with Own names from the start, his name) */
            *from = "battle unit (Doopliss, own name)";
            return msgSearch("btl_un_rampell");
        }
        if (unit->currentKind >= UNIT_GOOMBELLA && unit->currentKind <= UNIT_MS_MOWZ) {
            /* (a Pixl fights on its host's unit, the host's name on it: the member it is) */
            const int m = portMemberOfUnit(BattleTransPartyId(unit->currentKind), unit->kindParams);
            if (m > 7) {
                *from = "battle unit (worn)";
                return portMemberGameName(m);
            }
        }
        return portUnitShownName(unit->kindParams->name, part->partName, unit->currentKind == UNIT_YOSHI);
    }
    if (d->speakerName[0] == '\0') {
        return NULL;
    }
    if (strcmp(d->speakerName, "mario") == 0) {
        /* the one played now: Peach's and Bowser's turns are theirs (their scripts call them "mario" too); their
           names go through the Play as swap as the game's text does (with Peach the pick, Mario stands in for her
           in her interludes and the text calls her Mario) */
        const MarioWork* mario = marioGetPtr();
        if (mario != NULL && mario->characterId == 1) {
            *from = "mario (Peach's turn)";
            return portTrGame("Peach");
        }
        if (mario != NULL && mario->characterId == 2) {
            *from = "mario (Bowser's turn)";
            return msgSearch("btl_un_koopa");
        }
        *from = "mario";
        return msgSearch("btl_un_mario"); /* (the one played as, as the game's text names Mario) */
    }
    if (strcmp(d->speakerName, "party") == 0 || strcmp(d->speakerName, "(^x^)party") == 0) {
        /* (Goombella speaks from the party's place before she gives her name) */
        static const char* const kModel[8] = {NULL, "c_pkr", "c_pnk", NULL, NULL, NULL, "c_vivian", NULL};
        const int id = memberInSlot(marioGetPartyId());
        const char* name;
        *from = "party";
        name = partyName(id, from);
        return id >= 1 && id <= 7 && strcmp(*from, "party") == 0 ? asKnown(kModel[id], name) : name;
    }
    if (strcmp(d->speakerName, "extparty") == 0) {
        *from = "follower";
        return followerName(memberInSlot(marioGetExtraPartyId()), from);
    }
    {
        const char* own = ownName(d->speakerName);
        if (own != NULL) {
            *from = d->speakerName;
            return own[0] != '\0' ? own : NULL;
        }
    }
    return npcNameOf(npcNameToPtr_NoAssert(d->speakerName), from, 0);
}

/* the NPC's name by its model (game encoding), what it came from in from; NULL: none known (quiet: not logged) */
static const char* npcNameOf(NpcEntry* npc, const char** from, int quiet) {
    size_t i;
    int k;
    const char* models[3];
    const char* model;
    int unheard = 0;
    const char* unheardEn = NULL;
    npcModels(npc, models);
    for (i = 0; npc != NULL && i < sizeof(kRoles) / sizeof(kRoles[0]); i++) {
        if (strcmp(npc->description, kRoles[i].npc) == 0 &&
            (kRoles[i].map == NULL ||
             (gp != NULL && strncmp(gp->currentMapName, kRoles[i].map, strlen(kRoles[i].map)) == 0))) {
            static char sFrom[32];
            snprintf(sFrom, sizeof(sFrom), "role %s", kRoles[i].english);
            *from = sFrom;
            return storyName(kRoles[i].english);
        }
    }
    {
        /* the base game's people with names of their own: their name once heard, until then their kind's (below)
           or the game's "?????" */
        int matched, known;
        const char* en;
        const char* name = portWhoPerson(npc != NULL ? npc->description : NULL, models, gameTextLang(), &matched,
                                         &known, &en);
        if (matched && name != NULL && (known || namesFromStart())) {
            static char sFrom[48];
            snprintf(sFrom, sizeof(sFrom), "person %s", en);
            *from = sFrom;
            return name;
        }
        unheard = matched && name != NULL;
        unheardEn = en;
    }
    model = NULL;
    for (k = 0; k < 3; k++) {
        if (models[k] == NULL || models[k][0] == '\0') {
            continue;
        }
        if (model == NULL) {
            model = models[k]; /* (the one the log names when none has a row) */
        }
        {
            /* Luigi's friends (their models c_lp_*: his tales' scenes, and waiting in Rogueport to join him,
               luigi_join_pc.c): the name his party gives each (members_pc.c) */
            static const struct {
                const char* model;
                int friendId;
            } kLuigiFriends[] = {
                {"c_lp_gesso", PORT_SL_FRIEND_BLOOEY}, {"c_lp_bom", PORT_SL_FRIEND_JERRY},
                {"c_lp_met", PORT_SL_FRIEND_TORQUE},   {"c_lp_pansy", PORT_SL_FRIEND_HAYZEE},
                {"c_lp_moa", PORT_SL_FRIEND_SCREAMY},  {"c_lp_hannya", PORT_SL_FRIEND_PATTY},
            };
            for (i = 0; i < sizeof(kLuigiFriends) / sizeof(kLuigiFriends[0]); i++) {
                if (strncmp(models[k], kLuigiFriends[i].model, strlen(kLuigiFriends[i].model)) == 0) {
                    const char* name = portMemberGameName(portMemberOfLuigi(kLuigiFriends[i].friendId));
                    *from = models[k];
                    return name != NULL && name[0] != '\0' ? name : NULL;
                }
            }
        }
        for (i = 0; i < sizeof(kNames) / sizeof(kNames[0]); i++) {
            if (strncmp(models[k], kNames[i].prefix, strlen(kNames[i].prefix)) != 0) {
                continue;
            }
            *from = models[k];
            if (strcmp(kNames[i].prefix, "c_babyyoshi") == 0) {
                return pouchGetYoshiName();
            }
            {
                const char* name = kNames[i].tag != NULL ? msgOrNull(kNames[i].tag) : NULL;
                if (name == NULL && kNames[i].english != NULL) {
                    name = storyName(kNames[i].english);
                }
                return asKnown(models[k], name);
            }
        }
    }
    if (model == NULL) {
        return NULL;
    }
    if (unheard) {
        static char sFrom[48];
        snprintf(sFrom, sizeof(sFrom), "person %s, unheard", unheardEn);
        *from = sFrom;
        return msgSearch("btl_un_hatena");
    }
    *from = model;
    if (!quiet) {
        /* (once a model: a speaker this table has no name for, so a test or a report says which) */
        static char sUnknown[32];
        if (strncmp(sUnknown, model, sizeof(sUnknown) - 1) != 0) {
            snprintf(sUnknown, sizeof(sUnknown), "%s", model);
            printf("[speaker] no name for model %s\n", model);
            fflush(stdout);
        }
    }
    return NULL;
}

/* a speaker's own colour: soft, one of eight, by the name */
static GXColor colourOf(const char* name) {
    static const GXColor kColours[8] = {
        {0xFF, 0xD8, 0xD8, 0xF0}, {0xD8, 0xE8, 0xFF, 0xF0}, {0xD8, 0xFF, 0xDC, 0xF0}, {0xFF, 0xF0, 0xC8, 0xF0},
        {0xEC, 0xD8, 0xFF, 0xF0}, {0xC8, 0xF4, 0xF4, 0xF0}, {0xFF, 0xDC, 0xF0, 0xF0}, {0xE4, 0xEC, 0xD0, 0xF0},
    };
    unsigned h = 2166136261u;
    for (; *name != '\0'; name++) {
        h = (h ^ (unsigned char)*name) * 16777619u;
    }
    return kColours[h % 8u];
}

/* where the tag's plate (wide pw, 26 high) goes on the balloon: Name tag's corner ("who_speaks_tag": 0 top left, the
 * first place it had, 1 top right, 2 bottom left, 3 bottom right), its top-left in px, py. window->x, y is the
 * balloon's top-left (y up), window->height its width and window->width its height (msgWindow_Disp's arguments). The
 * plate straddles the top edge (16 out, 10 in) or sits on the bottom one's lobes, in from the corner; with a choice
 * open over the bottom edge it goes to the top edge (the choice would hide it); where the balloon's tail leaves that edge
 * (windowdrv.c's _windowDispGX_Message: its base at 0.38 or 0.7 of the width, a tenth wide, on the bottom edge or,
 * tailMode 8, the top) and the plate would cover it, the plate goes to the tail's other side if it fits there. */
static void tagPlace(const WindowEntry* window, f32 pw, f32* px, f32* py) {
    const int* corner = portSettingsDeclare("who_speaks_tag", 0, 0, 3);
    const int c = corner != NULL ? *corner : 0;
    const int right = c == 1 || c == 3;
    const int bottom = c == 2 || c == 3;
    const f32 wide = window->height;
    const f32 tall = window->width;
    const f32 left = window->x + 24.0f;
    /* (the right corner's place: in where the cloud curves; at the bottom, left of the next-page star) */
    const f32 rightX = window->x + wide - (bottom ? 80.0f : 40.0f) - pw;
    static int sLogged = -1;
    int flip = 0;
    *px = right && rightX > left ? rightX : left;
    /* (the bottom edge: up across the cloud's lower lobes, 8 over the balloon's lowest point, under its last line) */
    *py = bottom ? window->y - tall + 30.0f : window->y + 16.0f;
    if (bottom) {
        /* a choice open under the balloon (its select window, drawn over this one) would hide the tag: then it goes
           to the top edge, on the same side */
        extern WindowEntry* WinObjects;
        int i;
        for (i = 0; WinObjects != NULL && i < PORT_WINDOW_SLOTS; i++) {
            const WindowEntry* sel = &WinObjects[i];
            if ((sel->flags & WINDOW_FLAG_USED) && sel->type == WINDOW_TYPE_SELECT && sel->alpha > 0 &&
                *px < sel->x + sel->height && *px + pw > sel->x && *py > sel->y - sel->width && *py - 26.0f < sel->y) {
                flip = 1;
                *py = window->y + 16.0f;
                break;
            }
        }
    }
    if (sLogged != c) {
        static const char* const kCorner[4] = {"top left", "top right", "bottom left", "bottom right"};
        sLogged = c;
        printf("[speaker] tag at the %s\n", kCorner[c >= 0 && c < 4 ? c : 0]); /* (tests read it) */
        fflush(stdout);
    }
    if ((window->tailMode & 1) && (((window->tailMode & 8) != 0) != (bottom && !flip))) {
        Vec at;
        f32 base, baseY, tip, inside, atIn, atOut, lo, hi;
        if (window->tailMode & 0x10) {
            at = window->speakerPos;
        } else {
            Vec world = window->speakerPos;
            getScreenPoint(&world, &at);
            if (portViewMirrored()) {
                at.x = -at.x;
            }
        }
        /* the tail as _windowDispGX_Message draws it: from its base (inside the balloon: 0.2 of the height from the
           bottom, 0.175 from the top) 0.4 of the height out, leaning toward the speaker, a tenth of the width wide */
        base = window->x + wide * ((window->tailMode & 4) ? 0.7f : 0.38f);
        inside = (window->tailMode & 8) ? 0.175f * tall : 0.2f * tall;
        baseY = (window->tailMode & 8) ? window->y - inside : window->y - tall + inside;
        tip = base;
        if (at.y != baseY) {
            tip = base - (base - at.x) * (0.4f * tall) / ((window->tailMode & 8) ? at.y - baseY : baseY - at.y);
            if ((at.x >= base && tip > at.x) || (at.x < base && tip < at.x)) {
                tip = at.x;
            }
        }
        /* (where it crosses the plate: from 10 inside the edge to 16 outside) */
        atIn = base + (tip - base) * ((inside - 10.0f) / (0.4f * tall));
        atOut = base + (tip - base) * ((inside + 16.0f) / (0.4f * tall));
        lo = (atIn < atOut ? atIn : atOut) - 0.05f * wide - 6.0f;
        hi = (atIn > atOut ? atIn : atOut) + 0.05f * wide + 6.0f;
        if (*px < hi && *px + pw > lo) {
            if (!right && hi + pw <= window->x + wide - 24.0f) {
                *px = hi;
            } else if (right && lo - pw >= left) {
                *px = lo - pw;
            }
        }
    }
    {
        /* never off the picture: the tag stays on the balloon (a tall one at the top of the screen, a big HUD size or
           Message size, a wide or 4:3 frame, a phone's notch push it in: it then overlaps the balloon's edge, never
           outside the screen). The balloon is drawn under the HUD's transform: the screen's edges in its own units. */
        float m = 1.0f, ox = 0.0f, oy = 0.0f;
        f32 hw, lo, top, foot, sw, sl, st, sb;
#ifdef TTYD_BACKEND_AURORA
        if (!portHudMessageXf(window, &m, &ox, &oy)) {
            m = 1.0f;
            ox = oy = 0.0f;
        }
#endif
        hw = (portUiSafeHalfWidth() - 4.0f - ox) / m;
        top = (portUiSafeTop() - 2.0f - oy) / m;
        foot = (portUiSafeBottom() + 2.0f - oy) / m;
        lo = (-portUiSafeHalfWidth() + 4.0f - ox) / m;
        sw = (portUiHalfWidth() - ox) / m; /* (the picture's own edges: the test) */
        sl = (-portUiHalfWidth() - ox) / m;
        st = (240.0f - oy) / m;
        sb = (-240.0f - oy) / m;
        if (*px + pw > hw) {
            *px = hw - pw;
        }
        if (*px < lo) {
            *px = lo;
        }
        if (*py > top) {
            *py = top;
        }
        if (*py - 26.0f < foot) {
            *py = foot + 26.0f;
        }
        {
            /* (tests read it: whether the plate, as drawn, is inside the picture itself) */
            static int sOff = -1;
            const int off = *px < sl || *px + pw > sw || *py > st || *py - 26.0f < sb;
            if (off != sOff) {
                sOff = off;
                printf("[speaker] tag %s the screen (x %.0f..%.0f, y %.0f..%.0f)\n", off ? "off" : "on", *px,
                       *px + pw, *py - 26.0f, *py);
                fflush(stdout);
            }
        }
    }
}

int portSpeechBalloonUp(void) {
    extern WindowEntry* WinObjects;
    int i;
    for (i = 0; WinObjects != NULL && i < PORT_WINDOW_SLOTS; i++) {
        const WindowEntry* w = &WinObjects[i];
        if ((w->flags & WINDOW_FLAG_USED) && w->alpha > 0 &&
            (w->type == WINDOW_TYPE_NORMAL || w->type == WINDOW_TYPE_BOSS || w->type == WINDOW_TYPE_MAJO)) {
            return 1;
        }
    }
    return 0;
}

void portWhoSpeaksDraw(struct WindowEntry* window) {
    static char sLogged[96];
    char key[sizeof(sLogged)];
    int* mode = portSettingsDeclare("who_speaks", 0, 0, 2);
    const MsgWinData* d;
    const char* name;
    const char* from;
    GXColor plate = {0xFF, 0xFF, 0xFF, 0xE8};
    f32 w;
    u32 seed;
    if (window == NULL || window->alpha != 255 || window->userdata == NULL || window->userdata->address == NULL) {
        return;
    }
    d = (const MsgWinData*)window->userdata->address;
    noteRevealLine(d->tag); /* (any window's line can name someone, the tags on or off) */
    if (mode == NULL || *mode == 0) {
        return;
    }
    /* the speech balloons: a talk, a boss's, the Shadow Sirens' (not signs, the TEC's screen or the system's) */
    if (window->type != WINDOW_TYPE_NORMAL && window->type != WINDOW_TYPE_BOSS && window->type != WINDOW_TYPE_MAJO) {
        return;
    }
    name = speakerOf(d, &from);
    if (name == NULL || name[0] == '\0') {
        return;
    }
    snprintf(key, sizeof(key), "%s|%s", name, from); /* (a new name, or the same name from someone else) */
    if (strcmp(sLogged, key) != 0) {
        snprintf(sLogged, sizeof(sLogged), "%s", key);
        printf("[speaker] %s (%s)\n", name, from); /* (tests read it) */
        fflush(stdout);
        portDiscoverUsed("who_speaks");
        {
            /* tests: $TTYD_SPEAKER_SHOT=1: the first tagged balloon's picture ("balloon"), ten frames into it (an
               input script's talk presses through the lines, so a shot step of its own comes after the balloon) */
            static int sShot;
            if (!sShot && getenv("TTYD_SPEAKER_SHOT") != NULL) {
                sShot = 1;
                portShotRequestIn("balloon", 10);
            }
        }
    }
    if (*mode == 2) {
        plate = colourOf(name);
    }
    seed = portRandState(); /* (the font's random numbers kept) */
    FontDrawScale(0.75f);
    w = FontGetMessageWidth(name) * 0.75f;
    {
        f32 px, py;
        tagPlace(window, w + 20.0f, &px, &py);
        windowDispGX_Waku_col(0, plate, px, py, w + 20.0f, 26.0f, 8.0f);
        FontDrawStart_alpha(0xFF);
        FontDrawScale(0.75f);
        FontDrawColor((GXColor){0x30, 0x30, 0x30, 0xFF});
        FontDrawString(px + 10.0f, py - 4.0f, name);
    }
    FontDrawScale(1.0f);
    portRandSetState(seed);
}

const char* portWhoSpeaksNpcName(struct NpcEntry* npc) {
    const char* from;
    const char* own = npc != NULL ? ownName(npc->description) : NULL;
    if (own != NULL) {
        return own[0] != '\0' ? own : NULL;
    }
    return npc != NULL ? npcNameOf(npc, &from, 1) : NULL;
}
