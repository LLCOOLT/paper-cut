Music tracks
============

<!-- Made by tools/port/gen_music_tracks.py from the code; don't edit by hand. -->

The names a music file can take, in the music folder (Settings > Audio > Music folder) or a mod's `music/`
folder ([MODDING.md](MODDING.md#music-music-packs)). A file named after a track plays in its place: the game's
name or Paper Cut's readable name, in any case (`BGM_STG1_NOK1.ogg`, `petalburg.opus` and `Petalburg.flac` are
the same track). A track no file names plays as it always does.

Formats: WAV, OGG Vorbis, Ogg Opus (`.opus`), FLAC and MP3. A file loops at a
`<name>.loop` file's lines, else its own `LOOPSTART` and `LOOPLENGTH` (or `LOOPEND`) tags, else a WAV's
sampler loop, else as a whole; the numbers are in the file's own samples (48 kHz ones for Opus). Fanfares play
once.

```
LOOPSTART=441000
LOOPLENGTH=2646000
```

Names starting `BGM_M_` are a place's music as heard walking between its rooms. Other names (a file named
after nothing here) join Music shuffle's field music, or its battle music in a `battle/` folder, when
Soundtrack is set to shuffle your music with the game's.

## Field music

| Track | Readable name |
|---|---|
| `BGM_M_STG0_GOR1` |  |
| `BGM_M_STG0_TIK1` |  |
| `BGM_M_STG0_TIK2` |  |
| `BGM_M_STG0_CSN1` |  |
| `BGM_M_STG1_HEI1` |  |
| `BGM_M_STG1_NOK1` |  |
| `BGM_M_STG1_TORIDE1` |  |
| `BGM_M_STG1_GON1` |  |
| `BGM_M_STG2_WIN1` |  |
| `BGM_M_STG2_MRI1` |  |
| `BGM_M_STG3_URN1` |  |
| `BGM_M_STG3_TOU1` |  |
| `BGM_M_STG3_TOU2` |  |
| `BGM_M_STG4_USU1` |  |
| `BGM_M_STG4_GRA1` |  |
| `BGM_M_STG4_JIN1` |  |
| `BGM_M_STG5_MUJ1` |  |
| `BGM_M_STG5_DOU1` |  |
| `BGM_M_STG6_RSH1` |  |
| `BGM_M_STG6_RSH2` |  |
| `BGM_M_STG6_RSH3` |  |
| `BGM_M_STG6_HOM1` |  |
| `BGM_M_STG6_EKI1` |  |
| `BGM_M_STG6_PIK1` |  |
| `BGM_M_STG6_PIK2` |  |
| `BGM_M_STG7_BOM1` |  |
| `BGM_M_STG7_MON1` |  |
| `BGM_M_STG7_DUN1` |  |
| `BGM_M_STG7_DUN2` |  |
| `BGM_M_STG8_LST1` |  |
| `BGM_M_STG8_LST2` |  |
| `BGM_M_STG8_LST3` |  |
| `BGM_M_STGK_CASTLE1` |  |
| `BGM_STG0_GOR1` | `rogueport` |
| `BGM_STG0_TIK1` | `rogueport-sewers` |
| `BGM_STG0_TIK2` | `rogueport-sewers-2` |
| `BGM_STG0_CSN1` | `pianta-parlor` |
| `BGM_STG0_100DN1` | `pit-of-100-trials` |
| `BGM_STG1_HEI1` | `petal-meadows` |
| `BGM_STG1_NOK1` | `petalburg` |
| `BGM_STG1_TORIDE1` | `shhwonk-fortress` |
| `BGM_STG1_GON1` | `hooktail-castle` |
| `BGM_STG2_WIN1` | `boggly-woods` |
| `BGM_STG2_MRI1` | `great-tree` |
| `BGM_STG2_MRI2` | `great-tree-2` |
| `BGM_STG3_URN1` |  |
| `BGM_STG3_TOU1` | `glitzville` |
| `BGM_STG3_TOU2` | `glitzville-2` |
| `BGM_STG4_USU1` | `twilight-town` |
| `BGM_STG4_GRA1` | `twilight-trail` |
| `BGM_STG4_JIN1` | `creepy-steeple` |
| `BGM_STG5_MUJ1` | `keelhaul-key` |
| `BGM_STG5_DOU1` | `pirates-grotto` |
| `BGM_STG6_RSH1` | `excess-express` |
| `BGM_STG6_RSH2` | `excess-express-2` |
| `BGM_STG6_RSH3` | `excess-express-3` |
| `BGM_STG6_HOM1` | `riverside-station` |
| `BGM_STG6_EKI1` |  |
| `BGM_STG6_PIK1` | `poshley-heights` |
| `BGM_STG6_PIK2` | `poshley-heights-2` |
| `BGM_STG7_BOM1` | `fahr-outpost` |
| `BGM_STG7_MON1` | `moon` |
| `BGM_STG7_DUN1` | `x-naut-fortress` |
| `BGM_STG7_DUN2` | `x-naut-fortress-2` |
| `BGM_STG8_LST1` | `palace-of-shadow` |
| `BGM_STG8_LST2` | `palace-of-shadow-2` |
| `BGM_STG8_LST3` | `palace-of-shadow-3` |
| `BGM_STGK_CASTLE1` |  |
| `BGM_STGK_FIELD1` |  |
| `BGM_STGK_FIELD2` |  |
| `BGM_STGK_FIELD3` |  |
| `BGM_STGK_FIELD4` |  |
| `BGM_STGK_FIELD1_UP1` |  |
| `BGM_STGK_FIELD1_UP2` |  |
| `BGM_STGK_FIELD3_UP1` |  |
| `BGM_STGK_FIELD4_UP1` |  |

## Battle music

| Track | Readable name |
|---|---|
| `BGM_ZAKO_BATTLE1` | `battle` |
| `BGM_KOBOSS_BATTLE1` | `small-boss-battle` |
| `BGM_CHUBOSS_BATTLE1` | `boss-battle` |
| `BGM_BOSS_STG1_GONBABA1` | `hooktail-battle` |
| `BGM_BOSS_STG3_3RDLEADER1` |  |
| `BGM_BOSS_STG3_3WOMEN1` | `shadow-sirens-battle` |
| `BGM_BOSS_STG3_CHAMP1` | `rawk-hawk-battle` |
| `BGM_BOSS_STG3_GANCE1` | `macho-grubba-battle` |
| `BGM_BOSS_STG4_RUNPELL1` | `doopliss-battle` |
| `BGM_BOSS_STG4_FAKEMARIO1` |  |
| `BGM_BOSS_STG5_KORTESS1` | `cortez-battle` |
| `BGM_BOSS_STG5_SHIP1` |  |
| `BGM_BOSS_STG6_GREAT_MOAMOA1` | `smorg-battle` |
| `BGM_BOSS_STG8_3RDHEAD1` |  |
| `BGM_BOSS_STG8_WITCH` |  |
| `BGM_BOSS_STG8_KOOPA` | `bowser-battle` |
| `BGM_BOSS_STG8_LAST_BOSS1` | `shadow-queen-battle` |
| `BGM_BOSS_STG8_LAST_BOSS2` | `shadow-queen-battle-2` |

## Fanfares (play once)

| Track | Readable name |
|---|---|
| `BGM_BATTLE_WIN1` | `battle-won` |
| `BGM_BATTLE_WIN2` |  |
| `BGM_BATTLE_WIN3` |  |
| `BGM_BATTLE_LOSE1` | `battle-lost` |
| `BGM_FF_GET_STARSTONE1` | `crystal-star` |
| `BGM_FF_GET_KEYITEM1` | `key-item` |
| `BGM_FF_GET_BADGE1` | `badge` |
| `BGM_FF_GET_ITEM1` | `item` |
| `BGM_FF_GET_PARTY1` | `new-partner` |
| `BGM_FF_GET_STARPIECE1` | `star-piece` |
| `BGM_FF_GET_PERA1` |  |
| `BGM_FF_GET_IMPORTANT_ITEM1` |  |
| `BGM_FF_STG_START1` |  |
| `BGM_FF_ENV_SURPRISED1` |  |
| `BGM_FF_ENV_SURPRISED2` |  |
| `BGM_FF_ENV_SURPRISED3` |  |
| `BGM_FF_ENV_ADMIRE1` |  |
| `BGM_FF_ENV_SUCCESS1` |  |
| `BGM_FF_ENV_SUCCESS2` |  |
| `BGM_FF_GO_SLEEPING1` |  |
| `BGM_FF_ENV_CRISIS1` |  |
| `BGM_FF_ENV_TOU1` |  |
| `BGM_FF_ENV_TOU2` |  |
| `BGM_FF_ENV_TOU3` |  |
| `BGM_FF_ENV_RPL_APPEAR1` |  |
| `BGM_FF_ENV_SHIP_APPEAR1` |  |
| `BGM_FF_ENV_WITCH_APPEAR1` |  |
| `BGM_FF_ENV_BOKE1` |  |
| `BGM_FF_ENV_MAP1` |  |
| `BGM_FF_ENV_OPEN_DOOR1` |  |
| `BGM_FF_KUPPA_GOAL1` |  |
| `BGM_FF_KUPPA_DOWN1` |  |
| `BGM_FF_PEACH_DISCSET1` |  |
| `BGM_FF_POWERUP1` |  |
| `BGM_FF_POWERDOWN1` |  |
| `BGM_FF_MAIL_RECEPTION1` |  |
| `BGM_FF_MAIL_RECEPTION2` |  |
| `BGM_FF_MAIL_RECEPTION3` |  |

## Scenes, menus and the rest

| Track | Readable name |
|---|---|
| `BGM_TITLE1` | `title` |
| `BGM_DEMO1` | `storybook` |
| `BGM_DEMO2` |  |
| `BGM_DIGEST1` |  |
| `BGM_FILE_MENU1` | `file-select` |
| `BGM_OPENING1` | `opening` |
| `BGM_ENDING1` | `ending-1` |
| `BGM_ENDING2` | `ending-2` |
| `BGM_ENDING3` | `ending-3` |
| `BGM_ENDING4` | `ending-4` |
| `BGM_ENDING5` | `ending-5` |
| `BGM_STAFF_ROLL1` | `staff-roll` |
| `BGM_EVT_LECTURE1` |  |
| `BGM_EVT_PERAMAJIN1` |  |
| `BGM_EVT_NOK1` |  |
| `BGM_EVT_GONBABA_FLY1` |  |
| `BGM_EVT_GONBABA_FLY2` |  |
| `BGM_EVT_CASTLE1` |  |
| `BGM_EVT_QUIZ1` |  |
| `BGM_EVT_QUIZ2` |  |
| `BGM_EVT_DANGER1` |  |
| `BGM_EVT_DANGER2` |  |
| `BGM_EVT_DANGER3` |  |
| `BGM_EVT_DANGER4` |  |
| `BGM_EVT_HAPPY1` |  |
| `BGM_EVT_CYUCYURINA1` |  |
| `BGM_EVT_NOKO_SAIKAI1` |  |
| `BGM_EVT_USU1` |  |
| `BGM_EVT_JIN1` |  |
| `BGM_EVT_SAILING1` |  |
| `BGM_EVT_MINIGAME1` |  |
| `BGM_EVT_FRANKURI1` |  |
| `BGM_EVT_3RD_ENEMY` |  |
| `BGM_EVT_REST1` |  |
| `BGM_EVT_POWAN1` |  |
| `BGM_EVT_STG6_PIK1` |  |
| `BGM_EVT_STG2_MORI1` |  |
| `BGM_EVT_STG2_TAIJU1` |  |
| `BGM_EVT_WITCH1` |  |
| `BGM_EVT_CLOUDA1` |  |
| `BGM_EVT_STG2_PUNI1` |  |
| `BGM_EVT_STG2_PUNITOGE1` |  |
| `BGM_EVT_STG3_URON1` |  |
| `BGM_EVT_STG3_TOUGI1` |  |
| `BGM_EVT_STG3_EGG1` |  |
| `BGM_EVT_STG3_GANCE1` |  |
| `BGM_EVT_STG3_GANCE2` |  |
| `BGM_EVT_STG4_FAKEMARIO1` |  |
| `BGM_EVT_STG5_GHOST1` |  |
| `BGM_EVT_STG5_KORTESS1` |  |
| `BGM_EVT_STG5_VS_3RD_ENEMY` |  |
| `BGM_EVT_STG7_HUGE_GUN1` |  |
| `BGM_EVT_MAGNUM_APP1` |  |
| `BGM_EVT_KUPPA1` | `bowser` |
| `BGM_EVT_KUPPA2` |  |
| `BGM_EVT_STG8_3RDHEAD1` |  |
| `BGM_EVT_STG8_WITCH` |  |
| `BGM_EVT_COOKING1` | `cooking` |
| `BGM_EVT_STAGE_CLEAR1` |  |
| `BGM_EVT_ORGEL1` |  |
| `BGM_EVT_RUIJI1` |  |
| `BGM_EVT_PEACH_WALTZ1` | `peach-waltz` |
| `BGM_EVT_MARIO_HOUSE1` | `marios-house` |
| `BGM_EVT_MARIO_HOUSE2` |  |
| `BGM_EVT_PEACH1` | `peach` |
| `BGM_EVT_STG4_TRAIN1` |  |
| `BGM_EVT_DOT_MARIO1` |  |
| `BGM_EVT_STG3_AIRSHIP1` |  |
| `BGM_EVT_STG8_VOICE1` |  |
| `BGM_EVT_STG5_GHOST_SHIP1` |  |

## The remake's tracks

With the remake's music linked, a file named as the remake names its own track (its stream's file name), or
after the track's title as your copy of the remake gives it, plays where that track would. The titles are
read from your own files, so they aren't listed here.

## Paper Mario 64

With Paper Mario 64 linked, a file named after one of its songs plays wherever Paper Cut plays that song.

| Song | File name |
|---|---|
| Toad Town | `PM64_TOAD_TOWN` |
| Battle | `PM64_BATTLE` |
| Special Battle | `PM64_SPECIAL_BATTLE` |
| Jr. Troopa Battle | `PM64_JR_TROOPA_BATTLE` |
| Final Bowser Battle | `PM64_FINAL_BOWSER_BATTLE` |
| Goomba King Battle | `PM64_GOOMBA_KING_BATTLE` |
| Koopa Bros. Battle | `PM64_KOOPA_BROS_BATTLE` |
| Fake Bowser Battle | `PM64_FAKE_BOWSER_BATTLE` |
| Tutankoopa Battle | `PM64_TUTANKOOPA_BATTLE` |
| Tubba Blubba Battle | `PM64_TUBBA_BLUBBA_BATTLE` |
| General Guy Battle | `PM64_GENERAL_GUY_BATTLE` |
| Lava Piranha Battle | `PM64_LAVA_PIRANHA_BATTLE` |
| Huff N. Puff Battle | `PM64_HUFF_N_PUFF_BATTLE` |
| Crystal King Battle | `PM64_CRYSTAL_KING_BATTLE` |
| Pleasant Path | `PM64_PLEASANT_PATH` |
| Koopa Village | `PM64_KOOPA_VILLAGE` |
| Koopa Bros. Fortress | `PM64_KOOPA_BROS_FORTRESS` |
| Dry Dry Outpost | `PM64_DRY_DRY_OUTPOST` |
| Dry Dry Ruins | `PM64_DRY_DRY_RUINS` |
| Ruins Basement | `PM64_RUINS_BASEMENT` |
| Forever Forest | `PM64_FOREVER_FOREST` |
| Boo's Mansion | `PM64_BOOS_MANSION` |
| Gusty Gulch | `PM64_GUSTY_GULCH` |
| Shy Guy's Toy Box | `PM64_SHY_GUYS_TOY_BOX` |
| Toy Box Train | `PM64_TOY_BOX_TRAIN` |
| Jade Jungle | `PM64_JADE_JUNGLE` |
| Deep Jungle | `PM64_DEEP_JUNGLE` |
| Yoshi's Village | `PM64_YOSHIS_VILLAGE` |
| Yoshi's Panic | `PM64_YOSHIS_PANIC` |
| Master Battle | `PM64_MASTER_BATTLE` |
| Flower Fields | `PM64_FLOWER_FIELDS` |
| Sun Tower | `PM64_SUN_TOWER` |
| Crystal Palace | `PM64_CRYSTAL_PALACE` |
| Shiver City | `PM64_SHIVER_CITY` |
| Penguin Mystery | `PM64_PENGUIN_MYSTERY` |
| Starborn Valley | `PM64_STARBORN_VALLEY` |
| Peach's Castle Party | `PM64_PEACHS_CASTLE_PARTY` |
| Chapter End | `PM64_CHAPTER_END` |
| Chapter Start | `PM64_CHAPTER_START` |
| Item Upgrade | `PM64_ITEM_UPGRADE` |
| Kammy Koopa | `PM64_KAMMY_KOOPA` |
| Toad Town Tunnels | `PM64_TOAD_TOWN_TUNNELS` |
| Miniboss Battle | `PM64_MINIBOSS_BATTLE` |
| Club 64 | `PM64_CLUB_64` |
| Bowser's Castle Falls | `PM64_BOWSERS_CASTLE_FALLS` |
| Star Haven | `PM64_STAR_HAVEN` |
| Shooting Star Summit | `PM64_SHOOTING_STAR_SUMMIT` |
| Starship | `PM64_STARSHIP` |
| Bowser's Castle | `PM64_BOWSERS_CASTLE` |
| Bowser's Castle Caves | `PM64_BOWSERS_CASTLE_CAVES` |
| Bowser's Theme | `PM64_BOWSERS_THEME` |
| Bowser Battle | `PM64_BOWSER_BATTLE` |
| Peach's Wishes | `PM64_PEACHS_WISHES` |
| File Select | `PM64_FILE_SELECT` |
| Main Theme | `PM64_MAIN_THEME` |
| Bowser Attacks | `PM64_BOWSER_ATTACKS` |
| The End | `PM64_THE_END` |
| Stirring the Cake | `PM64_STIRRING_THE_CAKE` |
| Prisoner Peach | `PM64_PRISONER_PEACH` |
| Peach's Quiz | `PM64_PEACHS_QUIZ` |
| Whodunit | `PM64_WHODUNIT` |
| Sunshine Returns | `PM64_SUNSHINE_RETURNS` |
| Riding the Rails | `PM64_RIDING_THE_RAILS` |
| Riding the Whale | `PM64_RIDING_THE_WHALE` |
| New Partner | `PM64_NEW_PARTNER` |
| Playroom | `PM64_PLAYROOM` |
| Game Over | `PM64_GAME_OVER` |
| Taking a Rest | `PM64_TAKING_A_REST` |
| Battle Won | `PM64_BATTLE_WON` |
| Boo Minigame | `PM64_BOO_MINIGAME` |
| Level Up | `PM64_LEVEL_UP` |
| Mario Bros.' House | `PM64_MARIO_BROS_HOUSE` |
| Story | `PM64_STORY` |

## Super Paper Mario

With Super Paper Mario linked, a file named after one of its streams: these, or `SPM_` and any stream's own
name.

- `SPM_FRACKTAIL_BATTLE`
- `SPM_OCHUNKS_BATTLE`
- `SPM_FRANCIS_BATTLE`
- `SPM_MIMI_BATTLE`
- `SPM_MR_L_BATTLE`
- `SPM_DIMENTIO_BATTLE`
- `SPM_BONECHILL_BATTLE`
- `SPM_COUNT_BLECK_BATTLE`
- `SPM_BOWSER_BATTLE`
- `SPM_LINELAND_ROAD`
- `SPM_THE_BITLANDS`
- `SPM_TILE_POOL`
- `SPM_OUTER_SPACE`
- `SPM_WHOA_ZONE`
- `SPM_SAMMERS_KINGDOM`
- `SPM_SAMMER_GUY_DUEL`
- `SPM_CASTLE_BLECK`
- `SPM_FLIPSIDE_PIT`
- `SPM_FLIPSIDE_ARCADE`
- `SPM_FLIPSIDE_ARCADE_HALL`
- `SPM_IN_THE_DARKNESS`
- `SPM_MARIO_BROS_HOUSE`
- `SPM_BOWSERS_CASTLE`
- `SPM_MEGA_STAR`
- `SPM_LEVEL_START`
- `SPM_INN`
- `SPM_CHAPTER_CLEAR`
- `SPM_GAME_OVER`
