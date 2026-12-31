/* Who's speaking's named people (port/include/port/who_speaks_people.h): the base game's people with names of their
 * own, their names in each of the game's languages and when the player has heard them. Plain C, every build.
 *
 * Names: the game's own text, read from each disc's messages (msg/<lang>, the Japanese disc's msg): the Trouble
 * Center's client name (irai_client_NN, gor_02) where they are one, else the name Goombella's Tattle of them gives
 * (its message is the NPC's own name, in each map's file), or a battle unit's (a global btl_un_ tag, asked at run
 * time). The European languages' are Latin-1 as the discs', the Japanese Shift-JIS. Where a language's text never
 * names someone (Porter and Stewart are "the station manager" and "the blimp conductor" but in English) that
 * language has none, and their tag is their kind's, or none.
 *
 * Who is who: by model (the NPC's model file name, prefix), and where a model is several people's by the map's name
 * for the NPC (its setup's or evt_npc_entry's name, Shift-JIS) and the map (prefix of gp->currentMapName): the Toad
 * Bros. Bazaar's brothers are one model, Goomther and Goomez are both "クリボー１".
 *
 * Heard: a person is named once a line the player is shown has their name in the game's text language (whole word),
 * their Tattle included, kept on the file (PORT_GSWF_WHO_NAMES + id: ids never change), or, for those the story
 * names in a scene of its own, once the story is past it (storyFrom: a file from before this was kept). The save's own
 * marks tell of the lines it heard before that too (kKnownBy, kTroubles): who gives their name only in the first talk
 * (Wonky, Merluvlee...) would else never be named on a file past it. A line that calls someone by less than the tag
 * does ("Some call me Dour") names them as well (kAlso). Until then their tag is their kind's (a Goomba, a Toad) or
 * the game's "?????". tools/port/who_speaks_check.py reads all of this against the discs' text. */
#include "port/open_world.h"
#include "port/who_speaks_people.h"
#include "port/save_words.h"
#include "port/settings.h"
#include "port/text_fixes.h"
#include "port/tr.h"
#include "driver/swdrv.h"
#include "evt/evt_story.h"
#include "mario/mariost.h"

#include <stdio.h>
#include <string.h>

const char* msgSearch(const char* tag);

typedef struct {
    const char* names[6]; /* en, de, fr, es, it, ja; NULL: that language never names them */
    const char* tag;      /* a global message whose text is their name, in every language (names[] then unused) */
    int storyFrom;        /* named from this story point on, on any file (-1: only by a line) */
} Person;

/* by id: the save flag's index (never renumber, never reuse) */
static const Person kPeople[] = {
    /* 0 Podley ビーン: tattle gor_01 */
    {{"Podley", "Meister Bien", "Harry Cossec", "Don Bean", "Mastro Borlotto", "\x83r\x81[\x83\x93"}, NULL, STORY_STG4_35_ADVICE_FROM_PODLEY},
    /* 1 Podler マスター・ピーズ: tattle tou_01 */
    {{"Podler", "Bohnhard", "Harry Cover", "Don Pea", "Mastro Piso", "\x83}\x83X\x83^\x81[\x81" "E\x83s\x81[\x83Y"}, NULL, -1},
    /* 2 Herb T. ケーブル: tattle tik_00 */
    {{"Herb T.", "Meister Beam T.", "Gaibeule", "T. Norio", "Mastro Baffo", "\x83P\x81[\x83u\x83\x8B"}, NULL, -1},
    /* 3 Ishnail スネイル: tattle gor_02 */
    {{"Ishnail", "Mollusky", "Lima\xE7on", "Al Malone", "Al Lumacone", "\x83X\x83l\x83" "C\x83\x8B"}, NULL, -1},
    /* 4 Lucky ラッキー: tattle gor_03 */
    {{"Lucky", "Lucky-omb", "Bobaraka", "Bombone", "Fortunato", "\x83\x89\x83" "b\x83L\x81["}, NULL, -1},
    /* 5 Master Crash オクトール: tattle tou_10 */
    {{"Master Crash", "Bomb-asto", "Hector", "Bomba Loca", "Cannolicchio", "\x83I\x83N\x83g\x81[\x83\x8B"}, NULL, -1},
    /* 6 General White ホワイトしょうぐん: tattle bom_01 */
    {{"General White", "General Bomb-umm", "G\xE9n\xE9ral Blanc", "General Bomblanco", "Generale Candido Bucaneve", "\x83z\x83\x8F\x83" "C\x83g\x82\xB5\x82\xE5\x82\xA4\x82\xAE\x82\xF1"}, NULL, STORY_STG7_04_BACK_ONLINE},
    /* 7 Lahla テレナ: irai_client_11 */
    {{"Lahla", "Blinky", "Boonie", "Pili", "Maryboo", "\x83" "e\x83\x8C\x83i"}, NULL, -1},
    /* 8 Peeka ユーノ: tattle gor_03 */
    {{"Peeka", "Zwinky", "Boony", "Mari", "Boonita", "\x83\x86\x81[\x83m"}, NULL, -1},
    /* 9 Hamma Jamma エムシー: tattle tou_08 */
    {{"Hamma Jamma", "Thor", "Martin", "El Martillador", "Emme Kappa", "\x83G\x83\x80\x83V\x81["}, NULL, -1},
    /* 10 Darkly クラガリさん: tattle gor_02 */
    {{"Darkly", "Finstus", "Atone", "Tenebrio", "Moreno", "\x83N\x83\x89\x83K\x83\x8A\x82\xB3\x82\xF1"}, NULL, STORY_STG3_52_DARKLY},
    /* 11 Gloomer フレディ: tattle usu_00 */
    {{"Gloomer", "Freddy", "Fred", "Sombracio", "Paolino", "\x83t\x83\x8C\x83" "f\x83" "B"}, NULL, -1},
    /* 12 Mr. Hoggle ミスター・チン: tattle tou_01 */
    {{"Mr. Hoggle", "Bra Ten", "Mister Zhu", "P. Orcino", "Mastro Ciccio", "\x83~\x83X\x83^\x81[\x81" "E\x83`\x83\x93"}, NULL, -1},
    /* 13 Wonky スゴロー: tattle tik_00 */
    {{"Wonky", "Fabulas", "Doulos", "C. Sid", "Informatore informale", "\x83X\x83S\x83\x8D\x81["}, NULL, -1},
    /* 14 Grifty テイルワース: tattle gor_02 */
    {{"Grifty", "Walthervon", "Baladin", "Grifty", "Rolando", "\x83" "e\x83" "C\x83\x8B\x83\x8F\x81[\x83X"}, NULL, -1},
    /* 15 Fred スラリー: tattle bom_01 */
    {{"Fred", "Dynamitri", "Dynamitri", "Bombona", "Dinamo", "\x83X\x83\x89\x83\x8A\x81["}, NULL, -1},
    /* 16 Nob ニトロ: tattle bom_01 */
    {{"Nob", "Nitrov", "Nitrovarich", "Bombaar", "Nitro", "\x83j\x83g\x83\x8D"}, NULL, -1},
    /* 17 Rob ペントリット: tattle bom_01 */
    {{"Rob", "Salpjotr", "Pentritoff", "Bombowicz", "Detonante", "\x83y\x83\x93\x83g\x83\x8A\x83" "b\x83g"}, NULL, -1},
    /* 18 Swob ボムロフ: irai_client_30 */
    {{"Swob", "Bombov", "Bombonoff", "Bombanov", "Petardo", "\x83{\x83\x80\x83\x8D\x83t"}, NULL, -1},
    /* 19 Gob クロム: irai_client_26 */
    {{"Gob", "Explosov", "Crohme", "Bombovich", "Cromo", "\x83N\x83\x8D\x83\x80"}, NULL, -1},
    /* 20 Dazzle キラロ: tattle tik_00 */
    {{"Dazzle", "Funkelbart", "Sabrillin", "Lucio", "Collezionastro", "\x83L\x83\x89\x83\x8D"}, NULL, -1},
    /* 21 Merluvlee ミステール: tattle tik_00 */
    {{"Merluvlee", "Merlieblich", "Merladorable", "Merluli", "Merlastra", "\x83~\x83X\x83" "e\x81[\x83\x8B"}, NULL, -1},
    /* 22 Merlee サンデール: irai_client_14 */
    {{"Merlee", "Merlee", "Merlie", "Merl\xED", "Merluna", "\x83T\x83\x93\x83" "f\x81[\x83\x8B"}, NULL, -1},
    /* 23 Chet Rippo レベーラ: tattle tik_11 */
    {{"Chet Rippo", "Z. Orro", "Chet", "Chet Rippo", "Livellibus", "\x83\x8C\x83x\x81[\x83\x89"}, NULL, -1},
    /* 24 Lumpy モコリム: tattle gor_00 */
    {{"Lumpy", "Pinky", "Dufioul", "Jerbs", "Mousebio", "\x83\x82\x83R\x83\x8A\x83\x80"}, NULL, -1},
    /* 25 btl_un_monban: global btl_un_monban (tattle gor_02) */
    {{NULL, NULL, NULL, NULL, NULL, NULL}, "btl_un_monban", -1},
    /* 26 Garf ギース: irai_client_01 */
    {{"Garf", "Loranzo", "Picpiaf", "Monchu Elo", "Gazon", "\x83M\x81[\x83X"}, NULL, -1},
    /* 27 Goose グース: tattle gor_02 */
    {{"Goose", "Lanzetto", "Epieuf", "Ganvi Lan", "Gazot", "\x83O\x81[\x83X"}, NULL, -1},
    /* 28 Mousimilian マルチュロ: irai_client_05 */
    {{"Mousimilian", "Marcello", "Marcello", "Musga\xF1o", "Squitto", "\x83}\x83\x8B\x83`\x83\x85\x83\x8D"}, NULL, -1},
    /* 29 Pierre ピエール: tattle gor_02 */
    {{"Pierre", "Pierre", "Pierrot", "Muscarino", "Sbruffolo", "\x83s\x83G\x81[\x83\x8B"}, NULL, -1},
    /* 30 Goomther クリノ: irai_client_04 */
    {{"Goomther", "Gumbo", "Goomcr\xE9" "dul", "Goombi", "Goombolone", "\x83N\x83\x8A\x83m"}, NULL, -1},
    /* 31 Goomez パークリー: tattle gor_03 */
    {{"Goomez", "Parkumba", "Repogoom", "Goomart\xEDn", "Goombozio", "\x83p\x81[\x83N\x83\x8A\x81["}, NULL, -1},
    /* 32 McGoomba マークリー: irai_client_02 */
    {{"McGoomba", "Al Gumbone", "Mac Goom", "Goombersindo", "Goombolo", "\x83}\x81[\x83N\x83\x8A\x81["}, NULL, -1},
    /* 33 Goomfrey クリード: tattle gor_02 */
    {{"Goomfrey", "Gumbaniel", "Gooml\xE9on", "Goombasilio", "Goombocchio", "\x83N\x83\x8A\x81[\x83h"}, NULL, -1},
    /* 34 Goom Goom クリチェロ: irai_client_21 */
    {{"Goom Goom", "Gumberto", "Goombanova", "Goombinson", "GoombAAA", "\x83N\x83\x8A\x83`\x83" "F\x83\x8D"}, NULL, -1},
    /* 35 Swindell ボーロン: tattle gor_02 */
    {{"Swindell", "Klausie", "Maskrate", "Serrallonga", "Furfabio", "\x83{\x81[\x83\x8D\x83\x93"}, NULL, -1},
    /* 36 Larson ピルロー: tattle gor_00 */
    {{"Larson", "Ganovo", "Guetriche", "Curro", "Furfolo", "\x83s\x83\x8B\x83\x8D\x81["}, NULL, -1},
    /* 37 Eddie the Mask エディ: tattle tik_00 */
    {{"Eddie the Mask", "M. Asko", "Eddy", "Edu", "Furferio", "\x83G\x83" "f\x83" "B"}, NULL, -1},
    /* 38 Arfur ロッテン: irai_client_03 */
    {{"Arfur", "Wuff", "Ralf", "Rolfo", "Dammilosso", "\x83\x8D\x83" "b\x83" "e\x83\x93"}, NULL, -1},
    /* 39 Don Pianta モンテオーネ: tattle gor_03 */
    {{"Don Pianta", "Al Palmone", "Pianteone", "Forestone", "Don Malapalma", "\x83\x82\x83\x93\x83" "e\x83I\x81[\x83l"}, NULL, STORY_STG2_45_DAUGHTER_LOCATED},
    /* 40 Vinny モルカ: tattle gor_03 */
    {{"Vinny", "Faustelli", "Carlo", "Giovanni", "Il Cortese", "\x83\x82\x83\x8B\x83J"}, NULL, -1},
    /* 41 Tony モート: tattle gor_03 */
    {{"Tony", "Schlagani", "Livio", "Marcelo", "Il Dritto", "\x83\x82\x81[\x83g"}, NULL, -1},
    /* 42 Rocko プレドン: tattle gor_03 */
    {{"Rocko", "Trittone", "Alicio", "Angelo", "Il Bruto", "\x83v\x83\x8C\x83h\x83\x93"}, NULL, -1},
    /* 43 Francesca モニー: tattle gor_03 */
    {{"Francesca", "Palmina", "Monica", "Palmira", "Romoletta", "\x83\x82\x83j\x81["}, NULL, STORY_STG2_47_AFTER_GETTING_THE_TICKET},
    /* 44 Frankie ピートン: irai_client_19 */
    {{"Frankie", "Romanzo", "Python", "Fabrizio", "Giuliano", "\x83s\x81[\x83g\x83\x93"}, NULL, STORY_STG2_47_AFTER_GETTING_THE_TICKET},
    /* 45 Toadsworth キノじい: tattle gor_01 */
    {{"Toadsworth", "Toadsworth", "Papy Champi", "Maestro Kinopio", "Mastro Toad", "\x83L\x83m\x82\xB6\x82\xA2"}, NULL, -1},
    /* 46 Thriff T. キノチェロ: tattle gor_00 */
    {{"Thriff T.", "Mie T.", "Hapa T.", "T. Nisk", "Gino", "\x83L\x83m\x83`\x83" "F\x83\x8D"}, NULL, -1},
    /* 47 Plenn T. キノッシモ: irai_client_09 */
    {{"Plenn T.", "Ren T.", "Ergo T", "T. Nosk", "Pino", "\x83L\x83m\x83" "b\x83V\x83\x82"}, NULL, -1},
    /* 48 Niff T. キノッポ: tattle nok_00 */
    {{"Niff T.", "Bar T.", "Sold\xE9 T", "T. Toni", "Toadolo", "\x83L\x83m\x83" "b\x83|"}, NULL, -1},
    /* 49 Porter: tattle gor_04 (English only) */
    {{"Porter", NULL, NULL, NULL, NULL, NULL}, NULL, -1},
    /* 50 Laki ジュオーネ: tattle gor_04 */
    {{"Laki", "Lakitone", "Lakirail", "Lakione", "Gran Lakitu", "\x83W\x83\x85\x83I\x81[\x83l"}, NULL, -1},
    /* 51 Stewart: tattle gor_04 (English only) */
    {{"Stewart", NULL, NULL, NULL, NULL, NULL}, NULL, -1},
    /* 52 Pine T. Jr. キーノ: irai_client_12 */
    {{"Pine T. Jr.", "T. Dib\xE4r", "Anb\xE9 T", "T. Busko", "Toadino", "\x83L\x81[\x83m"}, NULL, -1},
    /* 53 Pine T. Sr. マッキノ: tattle jon_00 */
    {{"Pine T. Sr.", "T. Rottel", "Culo T", "T. Lodoi", NULL, "\x83}\x83" "b\x83L\x83m"}, NULL, -1},
    /* 54 Toce T. キノベス: tattle nok_01 */
    {{"Toce T.", "Mais T.", "Mijo T", "T. Dain", "Toady", "\x83L\x83m\x83x\x83X"}, NULL, -1},
    /* 55 Bomberto ボムトニオ: irai_client_06 */
    {{"Bomberto", "Bob-omsk", "Bombassis", "Bombazul", "Bombazio", "\x83{\x83\x80\x83g\x83j\x83I"}, NULL, -1},
    /* 56 Mayor Kroop 村長: irai_client_08 */
    {{"Mayor Kroop", "B\xFCrgermeister", "Patriarche", "Koopablo", "Sindaco di Borgofiore", "\x91\xBA\x92\xB7"}, NULL, -1},
    /* 57 Koopley ノコキチ: tattle nok_01 */
    {{"Koopley", "Koopador", "Koopak", "Koopol", "Koopericle", "\x83m\x83R\x83L\x83`"}, NULL, STORY_STG1_17_FATHER_AND_SON_REUNITED},
    /* 58 Koopie Koo ノコリン: tattle nok_01 */
    {{"Koopie Koo", "Koopine", "Koopline", "Koopatricia", "Koopamela", "\x83m\x83R\x83\x8A\x83\x93"}, NULL, -1},
    /* 59 Bub-ulber フラワーさん: irai_client_15 */
    {{"Bub-ulber", "Knospi", "Bub-ulb", "Bubulbo", "Fiorella", "\x83t\x83\x89\x83\x8F\x81[\x82\xB3\x82\xF1"}, NULL, -1},
    /* 60 Koopook ノッコス: irai_client_07 */
    {{"Koopook", "Koopiel", "Kooperch\xE9", "Koopock", "Koopus", "\x83m\x83" "b\x83R\x83X"}, NULL, -1},
    /* 61 Mayor Dour 村長: irai_client_17 */
    {{"Mayor Dour", "Dorfvorsteher", "Doyen", "Tenebrosio", "Sindaco di Casalcrepuscolo", "\x91\xBA\x92\xB7"}, NULL, -1},
    /* 62 Eve ダイアナ: irai_client_20 */
    {{"Eve", "Diana", "Diana", "Lugubrina", "Dina", "\x83_\x83" "C\x83" "A\x83i"}, NULL, -1},
    /* 63 Puniper プニタ: tattle mri_00 */
    {{"Puniper", "Bubulas", "Pounibo", "Punilio", "Fufurio", "\x83v\x83j\x83^"}, NULL, STORY_STG2_14_PUNI_ELDER_FREED},
    /* 64 Petuni プニコ: tattle mri_00 */
    {{"Petuni", "Bubulia", "Pounita", "Pun\xEDlope", "Fufulvia", "\x83v\x83j\x83R"}, NULL, STORY_STG2_20_PUNIO_AND_PETUNI},
    /* 65 Jabble トゲッチ: tattle mri_00 */
    {{"Jabble", "Pieksel", "Piclet", "Pinchito", "Picarletto", "\x83g\x83Q\x83" "b\x83`"}, NULL, STORY_STG2_18_JABBLE},
    /* 66 Pungry プノ: tattle mri_07 */
    {{"Pungry", "Bubuvsky", "Pouniggy", "Puno", "Fuglielmo", "\x83v\x83m"}, NULL, -1},
    /* 67 Pungent プーニン: tattle mri_07 */
    {{"Pungent", "Bubuvicz", "Poulignon", "Pun\xEDn", "Fufuliano", "\x83v\x81[\x83j\x83\x93"}, NULL, -1},
    /* 68 Puni Elder オババ: irai_client_10 */
    {{"Puni Elder", "Bubuma", "Matriarche", "Punicleta", "Matriarca dei Fufini", "\x83I\x83o\x83o"}, NULL, -1},
    /* 69 Doe T. ファビオ: irai_client_28 */
    {{"Doe T.", "Komi T.", "Fabian", "T. Doe", "Toadario", "\x83t\x83@\x83r\x83I"}, NULL, -1},
    /* 70 Pa-Patch コンポビー: tattle gor_00 */
    {{"Pa-Patch", "Big-omb", "Bomborgne", "Bomberto", "Galerio", "\x83R\x83\x93\x83|\x83r\x81["}, NULL, STORY_STG5_12_FLAVIO_AND_PA_PATCH},
    /* 71 Four-Eyes メガネさん: tattle gor_00 */
    {{"Four-Eyes", "Vierauge", "Binocles", "Gafitas", "Quattrocchi", "\x83\x81\x83K\x83l\x82\xB3\x82\xF1"}, NULL, STORY_STG5_31_FOUR_EYES},
    /* 72 Dupree ドンパン: tattle tou_01 */
    {{"Dupree", "Bellvis", "Belvis", "Afro", "Nando", "\x83h\x83\x93\x83p\x83\x93"}, NULL, -1},
    /* 73 Bandy Andy プロッツ: tattle tou_04 */
    {{"Bandy Andy", "Samum", "Ze Fuhin", "El Temerario", "Furfogon", "\x83v\x83\x8D\x83" "b\x83" "c"}, NULL, -1},
    /* 74 King K マイケル: tattle tou_10 */
    {{"King K", "Marono", "Kevin", "Macho Koopa", "Macho Koopa", "\x83}\x83" "C\x83P\x83\x8B"}, NULL, -1},
    /* 75 Shellshock リバース: tattle tou_08 */
    {{"Shellshock", "Morris", "Paul", "El Matador", "Koopasso", "\x83\x8A\x83o\x81[\x83X"}, NULL, -1},
    /* 76 Spiky Joe タンタン: tattle tou_08 */
    {{"Spiky Joe", "Flimsy", "Timoth\xE9" "e", "El Punz\xF3n", "Spinarossa", "\x83^\x83\x93\x83^\x83\x93"}, NULL, -1},
    /* 77 Koopinator ジョー: tattle tou_08 */
    {{"Koopinator", "Joe", "Joe", "La Trituradora", "Joe Kooparmato", "\x83W\x83\x87\x81["}, NULL, -1},
    /* 78 Cleftor ガンガン: tattle tou_10 */
    {{"Cleftor", "Felshelm", "Arthur", "Cabeza Dura", "Mortisio", "\x83K\x83\x93\x83K\x83\x93"}, NULL, -1},
    /* 79 Sir Swoop ポグ: tattle tou_10 */
    {{"Sir Swoop", "Flapp", "El Imine", "El Vampiro", "Swoopistrex", "\x83|\x83O"}, NULL, -1},
    /* 80 Bow レサレサ: tattle pik_01 */
    {{"Bow", "Buu", "Bouh", "Bow", "Lady Boo", "\x83\x8C\x83T\x83\x8C\x83T"}, NULL, -1},
    /* 81 Bootler セバスチャン: tattle pik_01 */
    {{"Bootler", "Buhutler", "Majord\xF4me", "Ambrosio", "Boolindo", "\x83Z\x83o\x83X\x83`\x83\x83\x83\x93"}, NULL, -1},
    /* 82 Zip Toad トロン: tattle rsh_01 */
    {{"Zip Toad", "Star T.", "Bolet Wood", "T. Zip", "Toadivo", "\x83g\x83\x8D\x83\x93"}, NULL, STORY_STG6_10_THE_CONDUCTOR_ZIP_TOAD},
    /* 83 Heff T. パック: tattle rsh_02 */
    {{"Heff T.", "Mampf T.", "Boulo T", "T. Nedor", "Ghiottoad", "\x83p\x83" "b\x83N"}, NULL, -1},
    /* 84 Sylvia シルビア: tattle pik_00 */
    {{"Sylvia", "Silbia", "Argelle", "Bombowitz", "Bomb-oniera", "\x83V\x83\x8B\x83r\x83" "A"}, NULL, -1},
    /* 85 Goldbob ゴールドマン: irai_client_25 */
    {{"Goldbob", "Goldfried", "Orboom", "Bombot\xEDn", "Bomb-oro", "\x83S\x81[\x83\x8B\x83h\x83}\x83\x93"}, NULL, -1},
    /* 86 Bub コナリキン: irai_client_29 */
    {{"Bub", "Bronzmuth", "Bairain", "Bombino", "Bomb-ottino", "\x83R\x83i\x83\x8A\x83L\x83\x93"}, NULL, STORY_STG6_09_BUBS_REQUEST},
    /* 87 Toodles マダム・ローズ: irai_client_23 */
    {{"Toodles", "Brillan T.", "Madame Rose", "T. Rose", "Signora Apollonia", "\x83}\x83_\x83\x80\x81" "E\x83\x8D\x81[\x83Y"}, NULL, -1},
    /* 88 Toadia キノビア: irai_client_27 */
    {{"Toadia", "Fan T.", "Epa T", "T. Silvia", "Toadiva", "\x83L\x83m\x83r\x83" "A"}, NULL, -1},
    /* 89 Ghost T.: tattle rsh_02 */
    {{"Ghost T.", NULL, NULL, "T. Asusto", NULL, NULL}, NULL, -1},
    /* 90 Chef Shimi コック: irai_client_22 */
    {{"Chef Shimi", "Koch", "Chef Sushi", "Cocinero", "Cuoco", "\x83R\x83" "b\x83N"}, NULL, -1},
    /* 91 btl_un_powan: global btl_un_powan */
    {{NULL, NULL, NULL, NULL, NULL, NULL}, "btl_un_powan", STORY_STG6_06_PENNINGTONS_ASSISTANT},
    /* 92 btl_un_batten_leader: global btl_un_batten_leader */
    {{NULL, NULL, NULL, NULL, NULL, NULL}, "btl_un_batten_leader", STORY_STG1_19_PEACH_TEC},
    /* 93 btl_un_sanders: global btl_un_sanders (Bobbery: through his door from the prologue on, named by Pa-Patch's
       mac_4_035 in the Flavio scene, gor_00, before he's met) */
    {{NULL, NULL, NULL, NULL, NULL, NULL}, "btl_un_sanders", STORY_STG4_33_MEET_BOBBERY},
    /* 94 Toadette キノピコ: the key-item lessons' teacher (c_jpiko*): "I'm Toadette!" (mri_10's lecture_s_boots_04,
       gor_01's lecture_u_hammer_04...) in each language's lesson text */
    {{"Toadette", "T. Tanja", "Toadette", "T. Ana", "Toadette", "\x83L\x83m\x83s\x83R"}, NULL, -1},
};
#define PEOPLE ((int)(sizeof(kPeople) / sizeof(kPeople[0])))
_Static_assert(PEOPLE <= (PORT_GSWF_WHO_NAMES_LAST - PORT_GSWF_WHO_NAMES_FIRST + 1) +
                              (PORT_GSWF_WHO_NAMES_MORE_LAST - PORT_GSWF_WHO_NAMES_MORE_FIRST + 1),
               "every person has a flag");

typedef struct {
    const char* model; /* model name prefix */
    const char* npc;   /* the map's name for the NPC (Shift-JIS), NULL any */
    const char* map;   /* map name prefix, NULL any */
    int person;
} Match;

static const Match kMatches[] = {
    {"c_pub_m", "\x83}\x83X\x83^\x81[", NULL, 0}, /* マスター */
    {"c_pub_m", "\x8E\xF0\x8F\xEA\x93X\x8E\xE5", NULL, 1}, /* 酒場店主 */
    {"c_barten", NULL, NULL, 2},
    {"c_binbo", NULL, NULL, 3},
    {"c_bom_deb", NULL, NULL, 4},
    {"c_bomhey", NULL, NULL, 5},
    {"c_bwhite", NULL, NULL, 6},
    {"c_bteresa2", "\x83o\x83j\x81[\x83" "e\x83\x8C\x83T", NULL, 7}, /* バニーテレサ */
    {"c_bteresa2", "\x93X\x88\xF5", NULL, 8}, /* 店員 */
    {"c_burosu_h", "\x83n\x83\x93\x83}\x81[\x83u\x83\x8D\x83X", "tou_", 9}, /* ハンマーブロス */
    {"c_f_mura", "\x83N\x83\x89\x83K\x83\x8A\x82\xB3\x82\xF1", NULL, 10}, /* クラガリさん */
    {"c_f_mura", "\x91\xBA\x90l\x82`", "usu_", 11}, /* 村人Ａ */
    {"c_bubusan", "\x83u\x83^\x91\xBA\x90l\x82`", "usu_", 11}, /* ブタ村人Ａ */
    {"c_hotdog", NULL, NULL, 12},
    {"c_joho_a", NULL, NULL, 13},
    {"c_joho_b", NULL, NULL, 14},
    {"c_hito_b", "\x83X\x83\x89\x83\x8A\x81[", NULL, 15}, /* スラリー */
    {"c_hito_b", "\x83j\x83g\x83\x8D", NULL, 16}, /* ニトロ */
    {"c_hito_b", "\x83y\x83\x93\x83g\x83\x8A\x83" "b\x83g", NULL, 17}, /* ペントリット */
    {"c_hito_b", "\x83{\x83\x80\x83w\x83" "CE", NULL, 18}, /* ボムヘイE */
    {"c_hito_b", "\x83{\x83\x80\x83w\x83" "CH", NULL, 19}, /* ボムヘイH */
    {"c_mania", NULL, NULL, 20},
    {"c_uranai", NULL, NULL, 21},
    {"c_majinai", NULL, NULL, 22},
    {"c_levela", NULL, NULL, 23},
    {"c_mokomoko", NULL, NULL, 24},
    {"c_monban", "\x93\x90\x91\xAF\x92" "c\x82P", NULL, 25}, /* 盗賊団１ */
    {"c_monban", "\x93\x90\x91\xAF\x92" "c\x82Q", NULL, 26}, /* 盗賊団２ */
    {"c_monban", "\x93\x90\x91\xAF\x92" "c\x82R", NULL, 27}, /* 盗賊団３ */
    {"c_tyusan", "\x83`\x83\x85\x81[\x82\xB3\x82\xF1\x82P", NULL, 28}, /* チューさん１ */
    {"c_tyusan", "\x83`\x83\x85\x81[\x82\xB3\x82\xF1\x82R", NULL, 29}, /* チューさん３ */
    {"c_kuribo_n", "\x83N\x83\x8A\x83{\x81[\x82P", "gor_01", 30}, /* クリボー１ */
    {"c_kuribo_n", "\x83N\x83\x8A\x83{\x81[\x82P", "gor_03", 31}, /* クリボー１ */
    {"c_kuribo_n", "\x83N\x83\x8A\x83{\x81[\x82R", "gor_01", 32}, /* クリボー３ */
    {"c_kuribo_n", "\x83N\x83\x8A\x83{\x81[\x82S", "gor_02", 33}, /* クリボー４ */
    {"c_kuribo_n", "\x83N\x83\x8A\x83`\x83" "F\x83\x8D", NULL, 34}, /* クリチェロ */
    {"c_borodo_n", "\x83{\x83\x8D\x83h\x81[\x82P", "gor_02", 35}, /* ボロドー１ */
    {"c_borodo_n", "\x83{\x83\x8D\x83h\x81[\x82Q", "gor_0", 36}, /* ボロドー２ */
    {"c_borodo_n", "\x83{\x83\x8D\x83h\x81[\x82R", "tik_00", 37}, /* ボロドー３ */
    {"c_roten_g", "\x83\x8D\x83" "e\x83\x93\x82R", NULL, 38}, /* ロテン３ */
    {"c_m_boss", NULL, NULL, 39},
    {"c_m_buka", "\x83}\x83t\x83" "B\x83" "A\x82P", NULL, 40}, /* マフィア１ */
    {"c_m_buka", "\x83}\x83t\x83" "B\x83" "A\x82Q", NULL, 41}, /* マフィア２ */
    {"c_m_buka", "\x83}\x83t\x83" "B\x83" "A\x82R", NULL, 42}, /* マフィア３ */
    {"c_m_ojo", NULL, NULL, 43},
    {"c_m_waka", NULL, NULL, 44},
    {"c_kino_ji", NULL, NULL, 45},
    {"c_gshop_m", "\x93X\x92\xB7", "gor_00", 46}, /* 店長 */
    {"c_gshop_m", "\x93X\x88\xF5", "gor_01", 46}, /* 店員 */
    {"c_gshop_m", "\x93X\x88\xF5", "muj_", 46}, /* 店員 */
    {"c_gshop_m", "\x93X\x92\xB7", "gor_01", 47}, /* 店長 */
    {"c_gshop_m", "\x93X\x88\xF5", "nok_00", 48}, /* 店員 */
    {"c_shasho_b", "\x89w\x88\xF5", "gor_04", 49}, /* 駅員 */
    {"c_jugem_n", "\x83W\x83\x85\x83Q\x83\x80\x82`", "gor_04", 50}, /* ジュゲムＡ */
    {"c_puku_s", NULL, NULL, 51},
    {"c_kokinopio", "\x83L\x81[\x83m", NULL, 52}, /* キーノ */
    {"c_suifu_k", "\x83}\x83" "b\x83L\x83m", NULL, 53}, /* マッキノ */
    {"c_kinopiko", "\x83m\x83R\x83m\x83RK", "nok_01", 54}, /* ノコノコK */
    {"c_suifu_b", "\x90\x85\x95v\x83{\x83\x80\x95\xBA\x82`", "gor_00", 55}, /* 水夫ボム兵Ａ */
    {"c_nokoson", NULL, NULL, 56},
    {"c_nokopapa", NULL, NULL, 57},
    {"c_nokorin", NULL, NULL, 58},
    {"c_flower", "\x83m\x83R\x83m\x83RF", NULL, 59}, /* ノコノコF */
    {"c_nokonoko", "\x83m\x83" "b\x83R\x83X", NULL, 60}, /* ノッコス */
    {"c_f_son", NULL, NULL, 61},
    {"c_bubusan", "\x83u\x83^\x91\xBA\x92\xB7", NULL, 61}, /* ブタ村長 */
    {"c_f_mama", "\x82\xA8\x82\xCE\x82\xB3\x82\xF1", NULL, 62}, /* おばさん */
    {"c_prival", NULL, NULL, 63},
    {"c_psister", NULL, NULL, 64},
    {"c_tchibi", NULL, NULL, 65},
    {"c_pjoho", "\x83v\x83j\x8F\xEE\x95\xF1\x89\xAE", NULL, 66}, /* プニ情報屋 */
    {"c_pshop", NULL, NULL, 67},
    {"c_psoncho", NULL, NULL, 68},
    {"c_kinopio", "\x83t\x83@\x83r\x83I", NULL, 69}, /* ファビオ */
    {"c_gara", NULL, NULL, 70},
    {"c_megane", NULL, NULL, 71},
    {"c_kiza", NULL, NULL, 72},
    {"c_borodo_g", "\x83u\x83\x8D\x83" "b\x83" "c", NULL, 73}, /* ブロッツ */
    {"c_borodo_g", "\x83u\x83\x8D\x83" "b\x83" "c\x83_\x83~\x81[", NULL, 73}, /* ブロッツダミー */
    {"c_touginoko", "\x83}\x83" "C\x83P\x83\x8B", NULL, 74}, /* マイケル */
    {"c_touginoko", "\x83}\x83" "C\x83P\x83\x8B\x83_\x83~\x81[", NULL, 74}, /* マイケルダミー */
    {"c_uranoko", NULL, NULL, 75},
    {"c_touginoko", "\x83" "E\x83\x89\x83m\x83R", NULL, 75}, /* ウラノコ */
    {"c_met_h", "\x83g\x83Q\x83\x81\x83" "b\x83g", "tou_", 76}, /* トゲメット */
    {"c_togenoko_b", "\x83g\x83Q\x83m\x83R\x83G\x81[\x83X", "tou_", 77}, /* トゲノコエース */
    {"c_sinnosuke_h", "\x83K\x83\x93\x83K\x83\x93", NULL, 78}, /* ガンガン */
    {"c_basabasa", "\x83|\x83O", NULL, 79}, /* ポグ */
    {"c_resaresa", NULL, NULL, 80},
    {"c_sebaschan", NULL, NULL, 81},
    {"c_haiyu", NULL, NULL, 82},
    {"c_kinodebu", NULL, NULL, 83},
    {"c_mamab", NULL, NULL, 84},
    {"c_papab", NULL, NULL, 85},
    {"c_konari", NULL, NULL, 86},
    {"c_rose", NULL, NULL, 87},
    {"c_kinopiko_g", NULL, NULL, 88},
    {"c_ghost_k", NULL, NULL, 89},
    {"c_kinopio", "\x82\xE4\x82\xA4\x82\xEA\x82\xA2", "rsh_", 89}, /* ゆうれい */
    {"c_puku_c", NULL, NULL, 90},
    {"c_powan", NULL, NULL, 91},
    {"c_shuryo", NULL, NULL, 92},
    {"c_bomt_n", NULL, NULL, 93},
    {"c_jpiko", NULL, NULL, 94},
};

/* what else the game's lines call someone (lang as names[]'s), where the tag's name is the Trouble Center's fuller one or
 * is spelled with capitals the lines don't have */
static const struct {
    int person;
    int lang;
    const char* name;
} kAlso[] = {
    {6, 3, "Bomblanco"},           /* "el general Bomblanco" */
    {6, 4, "Bucaneve"},            /* "Candido Bucaneve" */
    {12, 0, "Hoggle"},             /* "a Hoggle Hot Dog" */
    {39, 4, "Malapalma"},
    {56, 0, "Kroop"},              /* "That's Kroop, the mayor of Petalburg." */
    {61, 0, "Dour"},               /* "Some call me Dour." */
    {68, 0, "Puni elder"},
    {68, 0, "Elder"},
    {68, 4, "Matriarca"},
    {87, 4, "Apollonia"},
    {90, 3, "cocinero"},
    {90, 4, "cuoco"},
};

/* the lines that name someone, as the save tells they were heard: the story past storyFrom (-1: not told by it) or
 * GSWF(flag) set (-1: none), in the languages whose line does name them (langs: 1 << lang; ALL). Each row's line: its
 * map and tag. */
#define ALL 0x3F
#define EN (1 << 0)
#define FR (1 << 2)
#define IT (1 << 4)
static const struct {
    int person;
    int langs;
    int storyFrom;
    int flag;
} kKnownBy[] = {
    {3, ALL, -1, GSWF_GOR02_GUS_FIRST_TALK},              /* Ishnail: gor_02 gor_02_004 */
    {5, ALL, STORY_STG3_07_MINORS_9TH_TO_6TH, -1},        /* Master Crash: tou_10 stg3_tou_93_7 */
    {13, ALL, -1, GSWF_TIK00_WONKY_FIRST_TALK},           /* Wonky: tik_00 johoyaketi_00 */
    {14, ALL, -1, GSWF_GOR02_GRIFTY_FIRST_TALK},          /* Grifty: gor_02 johoyaperfect_00 */
    {20, ALL, -1, GSWF_TIK00_DAZZLE_FIRST_TALK},          /* Dazzle: tik_00 starmaniac_00 */
    {21, ALL, -1, GSWF_TIK00_MERLUVLEE_MET},              /* Merluvlee: tik_00 uranaisi_00 */
    {23, ALL & ~IT, -1, GSWF_TIK11_CHET_RIPPO_MET},       /* Chet Rippo: tik_11 powerdown_00 */
    {24, ALL, -1, GSWF_GOR00_LUMPY_FIRST_TALK},           /* Lumpy: gor_00 salari_before_002 */
    {24, ALL, -1, GSWF_GOR00_LUMPY_RETURN_TALK},          /* Lumpy: gor_00 salari_after_000 */
    {25, ALL, -1, GSWF_GOR02_GUS_DEFEATED},               /* Gus: global btl_un_monban (his name in his fight) */
    {40, EN, STORY_STG2_44_FINDING_DON_PIANTA, -1},       /* Vinny: gor_03 mac_2_052 */
    {45, ALL, STORY_STG1_18_PEACH_CAUGHT, -1},            /* Toadsworth: aji_16 peach_aji_34 */
    {58, ALL, -1, GSWF_NOK01_KOOPIE_KOO_MET},             /* Koopie Koo: nok_01 stg1_nok_64 */
    {58, ALL, -1, GSWF_HEI01_KOOPIE_KOO_FAREWELL},        /* Koopie Koo: hei_01 stg1_hei_12_02 */
    /* (the scene that opens the chapter; where he only says he's the mayor, in Spanish and Italian, he has introduced himself) */
    {61, ALL, STORY_STG4_00_WELCOME_TO_STAGE_4, -1},      /* Mayor Dour: usu_00 stg4_usu_10 */
    {68, ALL, STORY_STG2_14_PUNI_ELDER_FREED, -1},        /* Puni Elder: tik_03 mac_1_026 */
    {73, ALL, STORY_STG3_07_MINORS_9TH_TO_6TH, -1},       /* Bandy Andy: tou_10 stg3_tou_93_11 */
    {74, ALL, STORY_STG3_07_MINORS_9TH_TO_6TH, -1},       /* King K: tou_10 stg3_tou_93_6 */
    {78, ALL, STORY_STG3_07_MINORS_9TH_TO_6TH, -1},       /* Cleftor: tou_10 stg3_tou_93_13 */
    {79, EN, -1, GSWF_TOU_RANK11_SWOOPS_JOINS},           /* Sir Swoop: tou_10 stg3_tou_93_31 */
    {85, ALL, STORY_STG7_02_MAYOR_BOB, -1},               /* Goldbob: bom_02 stg7_bom_30 */
    {87, EN | FR, STORY_STG6_22_DOCUMENT, -1},            /* Toodles: rsh_04 stg6_rsh_169_04 */
    {90, ALL, STORY_STG6_05_GALLEY_KETTLE_DISCOVERED, -1}, /* Chef Shimi: rsh_02 stg6_rsh_56 */
    {94, ALL, STORY_STG2_21_03_SUPER_BOOTS, -1},          /* Toadette: mri_10 lecture_s_boots_04 */
};

/* who a solved Trouble has named: its client ("Want to take on Mayor Kroop's trouble?", asked before each is taken on),
 * and those its own talk names */
static const struct {
    signed char person;
    signed char trouble; /* 1-30: GSWF_TROUBLE_SOLVED_BASE + it */
} kTroubles[] = {
    {26, 1},  {32, 2},  {38, 3},  {30, 4},  {28, 5},  {55, 6},  {60, 7},  {56, 8},  {47, 9},  {68, 10},
    {7, 11},  {52, 12}, {22, 14}, {59, 15}, {61, 17}, {44, 19}, {62, 20}, {34, 21}, {90, 22}, {87, 23},
    {85, 25}, {19, 26}, {88, 27}, {69, 28}, {86, 29}, {18, 30},
    {33, 2},  {36, 4},  {54, 14}, /* (Goomfrey: gor_01 irai_02_00; Larson: gor_01 irai_04_001; Toce T.: nok_01 irai_14_00) */
};

static int flagOf(int id) {
    const int first = PORT_GSWF_WHO_NAMES_LAST - PORT_GSWF_WHO_NAMES_FIRST + 1;
    return id < first ? PORT_GSWF_WHO_NAMES_FIRST + id : PORT_GSWF_WHO_NAMES_MORE_FIRST + id - first;
}

/* the game's text for tag, or NULL where it has none */
static const char* msgOrNull(const char* tag) {
    const char* s = msgSearch(tag);
    return s != NULL && s != msgSearch(NULL) && s[0] != '\0' ? s : NULL;
}

/* person id's name in lang (game encoding), NULL none */
static const char* nameOf(int id, int lang) {
    const Person* p = &kPeople[id];
    if (p->tag != NULL) {
        return msgOrNull(p->tag);
    }
    if (id == 11 && lang == 0) {
        /* Text fixes (text_fixes_pc.c) has Goombella's Tattle of him say "Freddy" (the Japanese text's, the German's
           and the others'): his tag says what the text on screen does, the moment the switch is turned */
        const int* fixes = portSettingsDeclare(PORT_TEXT_FIXES_KEY, 1, 0, 1);
        if (fixes != NULL && *fixes != 0) {
            return "Freddy";
        }
    }
    if (lang < 0) {
        return p->names[0] != NULL ? portTrGame(p->names[0]) : NULL;
    }
    return lang < 6 ? p->names[lang] : NULL;
}

static int heard(int id, int lang) {
    const Person* p = &kPeople[id];
    const int bit = 1 << (lang > 0 && lang < 6 ? lang : 0);
    int i;
    if (gp == NULL) {
        return 0;
    }
    if ((p->storyFrom >= 0 && portStoryReached(p->storyFrom)) || swGet(flagOf(id))) {
        return 1;
    }
    for (i = 0; i < (int)(sizeof(kKnownBy) / sizeof(kKnownBy[0])); i++) {
        if (kKnownBy[i].person == id && (kKnownBy[i].langs & bit) &&
            ((kKnownBy[i].storyFrom >= 0 && portStoryReached(kKnownBy[i].storyFrom)) ||
             (kKnownBy[i].flag >= 0 && swGet(kKnownBy[i].flag)))) {
            return 1;
        }
    }
    for (i = 0; i < (int)(sizeof(kTroubles) / sizeof(kTroubles[0])); i++) {
        if (kTroubles[i].person == id && swGet(GSWF_TROUBLE_SOLVED_BASE + kTroubles[i].trouble)) {
            return 1;
        }
    }
    return 0;
}

const char* portWhoPerson(const char* npcName, const char* const models[3], int lang, int* matched, int* known,
                          const char** en) {
    int i, k;
    *matched = 0;
    *known = 0;
    *en = NULL;
    for (i = 0; i < (int)(sizeof(kMatches) / sizeof(kMatches[0])); i++) {
        const Match* m = &kMatches[i];
        int hit = 0;
        if (m->npc != NULL && (npcName == NULL || strcmp(npcName, m->npc) != 0)) {
            continue;
        }
        if (m->map != NULL && (gp == NULL || strncmp(gp->currentMapName, m->map, strlen(m->map)) != 0)) {
            continue;
        }
        for (k = 0; k < 3 && !hit; k++) {
            hit = models[k] != NULL && strncmp(models[k], m->model, strlen(m->model)) == 0;
        }
        if (!hit) {
            continue;
        }
        *matched = 1;
        *known = heard(m->person, lang);
        *en = kPeople[m->person].tag != NULL ? kPeople[m->person].tag : kPeople[m->person].names[0];
        return nameOf(m->person, lang);
    }
    return NULL;
}

/* a letter of a name (a word's: Latin-1's letters, digits, the hyphen of "Pa-Patch") */
static int wordByte(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-' ||
           (c >= 0xC0 && c != 0xD7 && c != 0xF7);
}

/* name at text[at] (a space in it any line break or space of the text's; a word may be broken over two lines, the
 * German text's "Dorfvor-\nsteher"): its length there, 0 not it */
static size_t nameAt(const char* text, size_t at, const char* name, int sjis) {
    size_t i, k = at;
    for (i = 0; name[i] != '\0'; i++, k++) {
        if (!sjis && i > 0 && name[i] != '-' && text[k] == '-' && text[k + 1] == '\n') {
            k += 2;
        }
        if (text[k] == '\0') {
            return 0;
        }
        if (name[i] == ' ' ? (text[k] != ' ' && text[k] != '\n') : text[k] != name[i]) {
            return 0;
        }
    }
    return k - at;
}

/* name in text as a word of its own (Japanese: at a character's start, no word edges; German: its genitive too,
 * "das Revier Molluskys") */
static int namedIn(const char* text, const char* name, int lang) {
    const int sjis = lang == 5;
    const size_t len = strlen(name);
    size_t at = 0;
    if (len == 0) {
        return 0;
    }
    while (text[at] != '\0') {
        const unsigned char c = (unsigned char)text[at];
        const size_t n = nameAt(text, at, name, sjis);
        if (n != 0) {
            size_t end = at + n;
            if (sjis) {
                return 1;
            }
            if (lang == 1 && text[end] == 's') {
                end++;
            }
            if ((!wordByte((unsigned char)name[0]) || at == 0 || !wordByte((unsigned char)text[at - 1])) &&
                (!wordByte((unsigned char)name[len - 1]) || !wordByte((unsigned char)text[end]))) {
                return 1;
            }
        }
        /* (Shift-JIS: a two-byte character's second byte is never a start) */
        at += sjis && ((c >= 0x81 && c <= 0x9F) || (c >= 0xE0 && c <= 0xFC)) && text[at + 1] != '\0' ? 2 : 1;
    }
    return 0;
}

/* the line has person id's name, or what else the lines call them (kAlso) */
static int linesName(const char* text, int id, int lang) {
    const char* name = nameOf(id, lang);
    int i;
    if (name != NULL && namedIn(text, name, lang)) {
        return 1;
    }
    for (i = 0; i < (int)(sizeof(kAlso) / sizeof(kAlso[0])); i++) {
        if (kAlso[i].person == id && kAlso[i].lang == lang && namedIn(text, kAlso[i].name, lang)) {
            return 1;
        }
    }
    return 0;
}

void portWhoPeopleHeard(const char* text, int lang) {
    int id;
    if (text == NULL || text[0] == '\0' || gp == NULL) {
        return;
    }
    for (id = 0; id < PEOPLE; id++) {
        if (!swGet(flagOf(id)) && linesName(text, id, lang)) {
            swSet(flagOf(id));
            printf("[speaker] heard the name of %s\n", kPeople[id].names[0] != NULL ? kPeople[id].names[0]
                                                                                       : kPeople[id].tag);
            fflush(stdout);
        }
    }
}
