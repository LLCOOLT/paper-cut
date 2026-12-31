# Archipelago, built in

[Archipelago](https://archipelago.gg) is a multiworld randomizer: several games, each with its items shuffled across all of them. Paper Cut joins an Archipelago room as a Paper Mario: The Thousand-Year Door player by itself: no disc patching, no Dolphin, no separate client program and no code mod to build. Type the room's address, your slot and its password, connect, and play.

This page covers how that works and what it shares with the existing TTYD Archipelago setup. Using the TTYD AP mod as a code mod (the older way, still supported) is in [MODDING.md](MODDING.md#archipelago).

## Playing

1. Someone generates a multiworld that includes a TTYD slot, with the [TTYD apworld](https://github.com/jamesbrq/ArchipelagoTTYD) installed in their Archipelago, and hosts it (on archipelago.gg or their own server).
2. In Paper Cut: Settings > Adventure > Randomizer > **Archipelago** (on the settings page, or the same page in the Start menu's Settings tab, also on the second screen), then **Server** (for example `archipelago.gg:38281`), **Slot** (your name in the multiworld) and **Password** if the room has one. On a controller, the Start menu page types them on the game's on-screen keyboard; the mouse, touch and a keyboard work there too.
3. **Connect**, then start or load a file.

No seed file is needed: the client asks the server what every one of your locations holds (`LocationScouts`) and writes those items where the game gives them, as a patched disc would have them. Picking up another player's item sends it to them; items others find for you arrive in the field, one at a time, each with a notice ("Received Super Boots from Luigi."). When the connection drops, the client connects again by itself (after 5, 10, 20, then every 60 seconds) and catches up; a wrong slot or password stops it until you connect again.

**DeathLink** (optional): when one player falls, everyone does. *As the slot says* follows the room's options; *On* and *Off* override them. A Game Over sends a death; a death from someone else ends Mario's run through the game's own Game Over as soon as he's free in the field (not in a battle, a map change, or while Peach or Bowser is played: once those are over). While one of Paper Cut's modes runs (a roguelike run, a challenge), its losses are its own: none is sent, and one that comes in waits until it's over. One still waiting as Mario falls himself, or as you leave for the title or load another file, takes him in no later file: a notice there says that a player fell.

**The goal** is reported to the server when it's reached: the Shadow Queen beaten, the Crystal Stars collected (as many as the slot asks), Bonetail beaten, or Zess T.'s recipes cooked (as many as the slot asks, as the Journal's recipe log counts them).

**Another world's item** lies in the field, and stands on a shop's shelf, as an *AP item* (a ring of six coloured coins made from the game's own coin, by a recipe from your disc): its name says whose it is and what ("Luigi's Hammer"), and its help line names that player's game.

**The tracker and the server's commands**: connected, the Archipelago panel also lists each region's checks (found and still to find; A, a tap or a click lists them), the hints about your slot, **Ask for a hint** (type an item's name: `!hint`), **Get an item** (`!getitem`, when the room allows it), **Release** (`!release`, A twice) and the server's messages.

The settings are kept in `archipelago.json` in the user folder (`server`, `slot`, `password`, `deathlink`: -1 as the slot says, 0 off, 1 on), and `archipelago_uuid.txt` keeps the id the server knows this player by.

### Your YAML

Archipelago needs a YAML file from each player before the room exists. The Archipelago page writes it: **Your YAML** (shown while not connected) has your **Name**, the **Goal** (the Shadow Queen, Crystal Stars, Bonetail or Zess T.'s recipes) and its count, the **First partner**, **Tattlesanity**, **Open West Side** and **Palace Skip**. **Save the YAML** writes `<name>.yaml` to the `archipelago` folder in the user folder, with every other option of the TTYD apworld at the apworld's own default (so the file is whole and can still be edited by hand), and says what to do next: give it to the room's host, or put it in your Archipelago's `Players` folder and generate; then type the room's server and your name and **Connect**. **Copy the YAML** puts its text on the clipboard (a phone's way to send it); **Open the YAML folder** shows the folder on a computer. The choices are kept in `archipelago/yaml_choices.json`.

The options come from the apworld's `Options.py`, read (not run) by [`tools/port/gen_ttyd_ap_options.py`](../tools/port/gen_ttyd_ap_options.py) into `port/archipelago/ttyd_ap_options.h`; run it again (`--check` fails while it is behind) when the apworld changes its options.

## What's interoperable

Paper Cut plays the room's TTYD game as the apworld defines it, so a Paper Cut player and a Dolphin player with the AP mod can be in the same multiworld, and a seed generated for one can be played by the other.

| | |
|---|---|
| Game name | `Paper Mario: The Thousand-Year Door` (the apworld's) |
| Item ids | the apworld's (`77772000` and up), each with the game item it stands for (its `rom_id`) |
| Location ids | the apworld's (`78780000` and up), each with where the game gives its item and the flag that marks it found |
| Slot data | read: `goal`, `goal_stars`, `goal_recipes_range`, `palace_stars`, `remote_items`, `death_link`, `shop_purchase_limit`, `westside`, `palace_skip`, `disable_intermissions`, `cutscene_skip`, `blue_pipe_toggle`, `yoshi_color`, `cooksanity`, `troublesanity`, `dazzle_rewards`, `tattlesanity`, `enemy_randomizer`, `enemy_formations`, `boss_randomizer` |
| Protocol | Archipelago's network protocol: `Connect` with `items_handling` 0b111 (every item, this world's own and the starting inventory included), `slot_data`, a lasting `uuid`, the `AP` and `DeathLink` tags; `LocationScouts`, `LocationChecks`, `StatusUpdate` (goal), `Bounce` (DeathLink), `ConnectUpdate`, `Set` (the room Mario is in, for trackers), `Say` (`!hint`, `!getitem`, `!release`); `PrintJSON` hints and `RoomUpdate` (hint points) read |
| Trackers | the room Mario is in is written to the server's data storage (`ttyd_room_<team>_<slot>`) |

The ids, names and places come from the apworld's published tables (`items.json`, `locations.json`, `Data.py`'s flag table), translated to the PC build by [`tools/port/gen_ttyd_ap.py`](../tools/port/gen_ttyd_ap.py) into `port/archipelago/ttyd_ap_data.h`.

### What the built-in game side does

- **Items received**: each one given through the game's own pouch (`pouchGetItem`), with the apworld's own ids handled as it defines them: the partners (they join the party), 10 coins, the Progressive Boots and Hammer (Super, then Ultra), a Crystal Star with its Star Power and a bar of Star Power. An item there's no room for waits until there is. The save keeps how many have been given, so loading an older save gives what it hadn't had yet.
- **Every place gives the seed's item in the game**, the server's copy then passed over: a script word that is the game's item there (another numbered key, a coin, a Shine Sprite block's empty word) takes the seed's, as do the places the apworld keeps in tables of the mod's own: **Dazzle's 15 rewards**, sold one at a time in order at the apworld's Star Piece counts (`Data.py`'s `dazzle_counts`); **the 20 Battle Trunks** in Glitzville's storage room once chapter 3's fight is won (their rule); **Zess T.'s 57 recipes** with *Cooksanity*, each one's first dish the place's item, and every ingredient Mario has ever held on her list to cook with; the **partners' joining scenes** (their own partner, another one, or an item, the partner's NPC then stepping away), the **four black chests**, the **Whacka's bumps**, the **Boo's gift** in the steeple, the Briefcase at Zip Toad's catch, and the troubles that pay coins and the Excess Express madam's.
- **The floor panels** (a Spin Jump beside one flips it) give their place's item: the game's own code always gave a Star Piece, whatever the place held.
- **The Westside shop's story shelves**: buying what the seed put on the Dried Shroom's shelf, then on the Dizzy Dial's, is the Pianta Parlor's password, as buying those two is; once a shelf's one-off item is found, the shelf sells its own item again rather than standing sold out.
- **Grubba's office** is open from the first fight in the Glitz Pit, as the apworld has it (the guard steps aside); the game shut it until Grubba's plans.
- **Grubba's bribe** (the mod's own, *Grubba Bribe Direction* and *Grubba Bribe Cost*): talk to Grubba in his office after the first fight, pick a place on the board and pay its price (the cost a place times the places moved; the direction the seed leaves free costs nothing) and he moves you there; your next match is the fighter just above. The minors' places (11 to 20) until you reach the major league, then 1 to 20, up to the title match. After chapter 3 Jolene keeps the deal at the same desk once you've signed up with her again. A server's seed (no seed file) doesn't carry these two options, so it plays the apworld's defaults: both ways, 20 coins a place. Nothing in the apworld's logic asks for it.
- **Locations found**: from the game's own flags where it has one for the place (about 340 of the apworld's locations, plus the tattles); the rest, which only the AP mod flags, by the pickup's own source: the field item it was (its saved flag, or the script word that made it), the shop shelf it was bought from, or the script word the event giving it read. Two places in one area that give the same item (Hooktail's Castle's Castle Keys, a Whacka's bumps) are two checks: the one picked up is the one checked. An item whose source isn't known is taken by its kind only when no other unchecked place in the area gives it. A place is found as its item goes into the pouch: with a full bag it still holds it. One thrown away, used at once or sent to storage from the full bag's list is found too.
- **This world's own items** come once each, from their place or from the server, and the file keeps which way (a bit a location for each, saved with the pouch: `AP_GIVEN` and `AP_COPIED` in `port/include/port/save_words.h`). One the game gave at its place is passed over when the server sends it back, also when it was found with the connection down and sent on a later start. One the server gave while its place is still to be found on this file (after a Game Over or an older save, or on a new file for the slot) isn't given there again: the place holds an AP item ("You already have Hammer."), a shop's shelf is sold out or sells its usual item. A place found with the disc's item in it (before the file was the slot's, or with no connection yet) and one the game had no room for get theirs from the server. Played with no connection since the start, the slot's file notes what is found all the same, and the checks go out at the next connection: with the slot's seed file chosen its items come as they do on a connection, without it the places give the disc's and Dazzle has nothing to sell (the Star Pieces his own badges take would be missing for the slot's rewards). A file that isn't known to be the slot's as the connection comes goes on as it was played until you say whose it is. A scene that never plays again (a partner's joining, a black chest, the Whacka's bumps) and was passed so is checked once connected, and what its place holds comes then.
- **Another world's item** in the game is nothing in the pouch: its finder sees whose it was ("Found Luigi's Hammer for Luigi."), and before that, its name and owner in the field and on a shelf.
- **The game options** (the apworld's own definitions, `Options.py`), played without the mod:
  - *Open West Side*: Zess T. stands aside from the start, as once her lens is delivered;
  - *Palace Skip*: the Thousand-Year Door opens onto the throne room's antechamber (Peach's scene, then Grodus), the first time (through chapter 8's title card) and after;
  - *Disable Intermissions*: Peach's and Bowser's intermissions are skipped every time, with the story and flags they'd have left (the same skip as Helpers > Skip and rewind > **Skip Peach's and Bowser's interludes**);
  - *Starting HP, FP, BP, level and coins*: given once, to a file still at level 1 (a seed file's options; a server's slot data doesn't carry them);
  - *Enemy Randomizer*, *Enemy Formations*, *Boss Randomizer* and their stat scaling: a seed file's own lineups (`enemies.bin`, `bosses.bin`), or, with the server's seed, drawn here with the apworld's own rules from the slot's options, the same every time for that seed and slot. Each fight's new enemies come from wherever the game has them (the Pit's fights first); one that can't be had keeps the fight's own;
  - *Goal: recipes*: counted from the Journal's recipe log;
  - *Permanent Peekaboo*, *Full Run Bar* (the Run Away gauge starts full), *0 BP First Attack*, *Faster Moon Speed* (Mario's speed on the moon as elsewhere), *Always Succeed Conditions* (the Glitz Pit's), *Experience Multiplier* (its percent), *Blue Pipe Warp* off (the sewers' blue switches aren't there), *Skip Epilogue* (from the palace straight to the credits);
  - *Badge BP Cost*, *Badge FP Cost*, *Partner FP Cost*: shuffled among the badges or moves, or random from 0 to 6, the same every time for that seed (First Attack and Power Bounce, which the option names as unique, keep theirs);
  - *Block Visibility* (all visible) and *Flip Panel Hints*: a spark marks each hidden block and each floor panel not yet flipped (a big one when Mario can flip it now);
  - *Yoshi Color* and *Yoshi Name*: his, once he's in the party;
  - *Grubba Bribe Direction* and *Grubba Bribe Cost*: Grubba's bribe in his office, above;
  - *Mirror Mode*, *Music* (silent, or shuffled), *Skip Cutscenes* (Helpers' **Skip scenes**, always) and *Fast Travel*: Paper Cut's own settings, held at the seed's value while the session plays (settings.txt keeps yours). In an Archipelago file Fast travel is on whatever the seed says: it is the one-way trips' way back;
  - *Starting Partner* (the item at Goombella's place), *Remote Items*, *Shop Purchase Limit*, *Tattlesanity*, *Troublesanity*, *Dazzle Rewards*, *Cooksanity* and *DeathLink*: as above;
  - *In-Game Tracker*: the Archipelago page's tracker (always there);
  - the rest only shape the seed when it's generated (*Star Shuffle*, *Piecesanity*, *Shopsanity*, *Shinesanity*, *Keysanity*, *Pit Items*, *Limit Chapter Logic* and *Limit Chapter 8*, *Required Stars*, *Encounter Shuffle Type*): the game plays the placements they made.

  A seed file's `options.json` carries every option; a server's seed (no seed file) only the slot data's above, so the others stay the game's own (and the palace door, whose required chapters the slot data doesn't name, opens with any of its stars). Two aren't the game's to play: *Console Mode* (the mod's build for a console) and *Multiplayer* (the mod's other players shown in the field).

### Chapters in any order

The apworld's logic opens the chapters in any order: a chapter is reachable once its way in is (the Blimp Ticket for Glitzville, the Old Letter, Yoshi and the Tube Curse for Keelhaul Key...), whichever chapters are done. The game's own story opens them one after another, so the built-in client plays the room's seed as an open world, as Paper Cut's own randomizer does ([RANDOMIZER.md](RANDOMIZER.md#paper-cuts-open-world-chapters-1-to-8-no-mod)): a file started while connected (or connected to before its prologue is over) keeps each chapter's story on its own, and each chapter's way in asks what the apworld asks:

- **Rogueport** stays where the prologue leaves it: its scenes after a chapter (Don Pianta's Blimp Ticket, Podley's Old Letter, the wedding ring and the Train Ticket, the troubles the board posts later) don't play. Their places are checked when Mario is in their rooms and the apworld's own rule for them holds, and the server gives what they hold, as any item.
- **The west side**: the Contact Lens in hand is Zess T.'s, and she stands aside (as with *Open West Side*).
- **Hooktail's Castle**: the Sun and Moon Stones in hand show their sockets in the field before the castle.
- **The Great Tree**: Flurrie's gust opens it whenever she's in the party.
- **Keelhaul Key**: Flavio sails once Mario holds the Old Letter; the sewers' blue pipe lands Mario on the island as the ship would. **Pirate's Grotto**: with Bobbery in the party and the Skull Gem in hand, the island's story is at Skull Rock.
- **Riverside Station**: Zip Toad's catch goes on without a Briefcase Mario doesn't have.
- **The moon**: General White is awake when Mayor Dour asks for him, and the Goldbob Guide in hand is Goldbob's go-ahead for the cannon.
- **The Thousand-Year Door** opens with the slot's palace stars, any of them (with *Palace Skip*, its goal stars), chapter 7 done or not.
- **A chapter's places that its story gives only in its own order** (Flurrie; the Glitz Pit's two keys, the belt and the Gold Star; the Superbombomb, Vivian, the parrot's room's four and the Ruby Star; Chuckola Cola, Bobbery and the Skull Gem; the train's diary, blanket and Vital Paper; the Goldbob Guide), where the apworld asks only its own rule (the Skull Gem: Yoshi and the Coconut, not Bobbery's rescue first), are checked and given in their area once that rule holds. A scene that plays after all goes on with the game's own item and gives nothing of the seed's again (no second partner, no second chest prize).
- **The one-way trips** (Flavio's ship, the train's first ride, the cannon) have their way back: Fast travel, on in such a file, so every region comes and goes as freely as the apworld's logic takes it.

None of Paper Cut's own placements, partner items or one-way trip checks apply to such a file: the server's seed is the world. [`tools/port/ap_open_check.py`](../tools/port/ap_open_check.py) checks the two against each other: it runs the apworld's region connections (`Regions.py`, `StateLogic.py`) for every option that changes the world's shape (*Blue Pipe Warp*, *Open West Side*, *Palace Skip*, the goal, the palace's and the goal's stars, *Star Shuffle*), finds every smallest set of items each connection opens with, and fails if the game's ways in (Paper Cut's open world's, `port/archipelago/pc_world.h`, as an Archipelago file changes them) don't lead there with that set. It does the same for every place the game gives in an order of its own or by a scene the client checks: with every smallest set of items its region and its rule (`json/rules.json`) need, the game must give it (36 places, none it doesn't). The Pit of 100 Trials' way in is taken from the apworld, not modelled from the game.

A file started before connecting, past its prologue, keeps the game's own story.

**The prologue** is the game's own (the apworld has none: its Rogueport and sewers are open from the start). Its way to the Thousand-Year Door stays open whatever the seed holds: while a file is in its prologue, tik_04's Black Key and tik_19's black chest give the game's own key and Plane Mode (Frankly's walk to the door needs the plane), their places still checked by their flags and their items sent by the server; Mario keeps that Plane Mode. The two places the apworld checks by the TTYD AP mod's own counter, *Goombella* (her joining) and *Power Smash* (Professor Frankly's badge lecture), are checked from the story itself, so a prologue played before connecting still sends them. Dazzle opens once the badge lecture is over, as in the game.

### One file, one slot

A slot is played only on its own file: a check, or the goal, can't be taken back from a room, and an item given can't be taken out of a save. A new file started while connected is the slot's, and the file keeps which room (its seed) and slot it belongs to. On any other file nothing is sent, given or changed, and the enemies, prices and places are the game's own:

- another room's or slot's file, or one of the built-in randomizer's: a notice says so;
- a file that doesn't say (a normal file, or one from before files kept their slot): the game asks once whether it is the slot's, **No** first. The answer is kept in the file at its next save. Playing online, the answer is given on the Archipelago page instead. After a No, **Use this file for the slot** on that page changes it.

Archipelago files from 0.6.0 and 0.7.0 with their chapters in any order carry their seed and slot already and go on without a question. Copies of a file belong to the same slot. A seed file chosen for another room or slot plays nothing until the right one is chosen. **Disconnect** is remembered: the next start doesn't connect by itself until **Connect** is pressed. In someone else's world (playing together as a guest) the slot rests.

### Without the TTYD AP mod

Every location gives its seed's item in the game, and every option the game itself plays is played. What's left:

- items lying in the room Mario is in when the server's seed first arrives are the disc's until he comes back (connect at the title, then load your file); the seed's item for one he takes comes from the server;
- a server's seed (no seed file) carries only the slot data's options, so the others are the game's own (said once on connecting: choose the slot's `.apttyd` with the page's **Choose a seed...** for *Full Run Bar*, *Permanent Peekaboo*, the costs and the rest);
- the mod's own additions with no place in the game (*Multiplayer*'s other players, *Console Mode*), above.

With the mod installed (a code mod named TTYDAP), the client hands the game side to it, as before.

## Paper Cut's own world

Paper Cut also has an Archipelago world of its own, `Paper Cut` ([`tools/archipelago/papercut`](../tools/archipelago/papercut)), for Paper Cut's features rather than TTYD's items. The story plays as the game has it: nothing in it moves, so every check is reached by playing on.

- **Checks**: the game's achievements (the Achievements page's, each earned on the slot's file) and each Special place's first visit. Achievements that need a second player, or many hours (every badge, level 99...), are checks only with *Multiplayer Checks* or *Long Checks*; Paper Mario 64's and Super Paper Mario's only with the game linked (*Paper Mario 64 Linked*, *Super Paper Mario Linked*). Achievements only another kind of file earns (a randomizer file, a hardcore file, Master Quest) aren't checks, and nor are those a file can miss for good (*Early Bird* and the challenge seals); a room made with an older `papercut.apworld` still has them, and the game still sends them there.
- **Items**: each mode (*Modes as Items*: it stays hidden on the file, its host in the world too, until found), each Special place (its trip offered only once found), each Paper Mario 64 partner and each Pixl (it joins only once found), each of Luigi's partners (*Luigi's Partners*: he joins as soon as he's found and his partner is with Mario; until then his Rogueport NPC isn't ready yet), and the game's own items as filler (Mushrooms, syrups, Star Pieces, Shine Sprites, 10 coins). An achievement earned in a mode needs that mode's item.
- **Goal**: the Shadow Queen beaten, the end credits seen, or *Achievement Goal* of the slot's achievement checks.
- **DeathLink**, as with TTYD's.

Connecting is the same: the client tries the slot as TTYD's first, and when the server answers that it plays another game (`InvalidGame`), as `Paper Cut`. A new file started while connected to such a slot becomes that slot's (its save words keep the slot), and so does one the player says is its (above, *One file, one slot*): its gates hold whether connected or not, it keeps its own count of the slot's items, and any other file is never gated. A file of another slot (another Paper Cut slot's, or a TTYD slot's) is left as it is: nothing is given or checked on it, and a notice asks for the slot's own file or a new one. An achievement is counted when it's earned, or when its progress is at its goal (with Achievements switched off it isn't earned, but its check still goes out).

Its tables are written from Paper Cut's own code by [`tools/port/gen_papercut_ap.py`](../tools/port/gen_papercut_ap.py): the achievements (`port/src/common/achievements_pc.c`), the modes (`port/settings/settings_layout.cpp`), the Special places (`port/src/common/special_places_pc.c`), the Paper Mario 64 partners (`port/include/port/pm64.h`), the Pixls (`port/src/common/spm_pixls_pc.c`) and Luigi's partners (`port/include/port/superluigi.h`), into the world's `data.json` and the game side's `port/archipelago/papercut_ap_data.h`. An id once given is kept (by its row's kind and tag). `gen_papercut_ap.py --check` fails when either is out of date; `--apworld papercut.apworld` packs the world for Archipelago's `custom_worlds`. It was written from Archipelago's public world API and Paper Cut's own code only.

### What the randomizer's More finds would need here

[More finds and more partners](RANDOMIZER.md#more-finds-and-more-partners) belong to the built-in randomizer only; no Archipelago item or place was added or changed for them. To offer them in a multiworld, a world file would need:

- **Items:** the badges (Paper Cut's, the unused ones, PM64's) as filler or useful, and the Pixls and PM64, Luigi's and Kersti as useful, never progression. A player's own badge designs can't be items, since every player's differ.
- **An option for each linked game**, so nothing is sent to a player who hasn't linked it.
- **Places:** the shops' shelves as one-time places, with needed things free, or a rule that counts coins. The Pit and Dazzle stay excluded from progression.
- **Crystal Stars as items**, with an event at each chapter's end, since the door counts stars and Rogueport's story counts chapters.

## How it's built

| Part | Where |
|---|---|
| The protocol client: connect, room info, data package, items, checks, scouts, goal, DeathLink, data storage | `port/archipelago/ap_client.cpp` |
| WebSocket: WinHTTP on Windows; a socket with Mbed TLS for `wss://` everywhere else (`$TTYD_AP_SOCKET=mbedtls` uses it on Windows too) | `port/archipelago/websocket.cpp`, `ap_tls_socket.cpp` |
| The session: the server's seed, placing items, checks, the goal, reconnecting | `port/archipelago/ttyd_ap.cpp` |
| The built-in game side: giving items, notices, DeathLink | `port/archipelago/ap_native.cpp`, `port/src/common/ap_native_game_pc.c` |
| The Start menu page: the settings, the tracker, hints and the server's commands | `port/settings/features/archipelago_page.cpp` |
| Where an item comes from (the pickup's source), another world's item shown, the seed's game rules | `port/src/common/ap_native_game_pc.c` (`port/include/port/ap_native.h`) |
| The enemy and boss randomizers | `port/archipelago/ap_enemies.cpp`, `port/src/common/ap_enemies_pc.c`, the table `port/archipelago/ttyd_ap_enemies.h` ([`tools/port/gen_ttyd_ap_enemies.py`](../tools/port/gen_ttyd_ap_enemies.py)) |
| The AP item's icon | `port/assets/luigi/art/recipes/archipelago.recipe` |
| Paper Cut's own world: the slot's items, checks and goal; the file's gates | `port/archipelago/papercut_ap.cpp`, `port/src/common/ap_native_game_pc.c` (`portPcApLocked`) |

The TLS link stays on TLS 1.2: online play's relay link may be doing TLS on its own thread at the same time, and Mbed TLS's newer key handling isn't built for two threads. Certificates are checked against the same roots online play ships.

A connection with no seed file chosen takes the server's seed. A seed file (`.apttyd`) still works as before: its placements and options are applied at start, and the server is used for items and checks.

**Choose a seed...** on the Archipelago page (the Start menu's and the settings page's, on every platform: phones and tablets too) picks the slot's `.apttyd` with the system's own file picker. The file is untrusted: it is read up to 16 MB, copied to `archipelago/seeds/<seed>_P<slot>_<name>.apttyd` in the user folder, and checked there with the seed loader's own zip reader and JSON parser (`options.json` must name a seed, a player and a slot; `options.json` and `locations.json` are size-capped from the zip's directory before they are read). A file that isn't a seed is refused, and its copy is deleted. A good one becomes the next start's seed (`archipelago.json`'s `seed`, relative to the user folder), and its player fills **Slot**. The page then shows the seed, the player and slot, its places, and **Seed's options** (every option the file sets: *Full Run Bar*, *Permanent Peekaboo*, the costs...). **Restart now** applies it where the program can restart itself (on a phone: close and reopen the app). **Clear the seed** goes back to the server's seed. Tests answer the picker with `$TTYD_AP_SEED_PICK` (paths, `;` between them, one per pick).

## Licences, and how this was written

- The **TTYD apworld** ([jamesbrq/ArchipelagoTTYD](https://github.com/jamesbrq/ArchipelagoTTYD)) is MIT-licensed. Its item and location ids, names and places are facts its tables publish; Paper Cut reads them to interoperate.
- The **TTYD AP mod** ([jamesbrq/TTYDAP](https://github.com/jamesbrq/TTYDAP)) is GPL-3.0. None of its code or data is in Paper Cut, and none of it was read: the built-in game side (the places, the options, the scenes' places) was written from Archipelago's public protocol documentation, the apworld's published options, tables and rules (what each option or location means) and the decomp (where the game does it).
- **Archipelago** itself is MIT-licensed; only its protocol documentation was used.

## Testing

[`tools/port/ap_standin_server.py`](../tools/port/ap_standin_server.py) is a small stand-in Archipelago server (Python's standard library): one room, one TTYD slot and another player whose finds it receives, with the items, locations and scout answers given on its command line. It logs every command the client sends. The scenario `ap_client_standin` (`tools/port/testpass.py run ap_client_standin`) starts it, connects with no seed file and no mod, and checks the connection, the server's seed, two items received and one location sent. The stand-in also answers `!hint`, `!getitem` and `!release`, and sends a DeathLink on its own (`--deathlink-after`, or `--deathlink-on-tag` as soon as the client turns DeathLink on). More scenarios: `ap_source_castle_key` (two places in one area giving the same item: the one picked up is checked), `ap_remote_item_shown` (another world's item named in the field), `ap_deathlink_in` (a DeathLink through the game's Game Over, not sent back), `ap_commands_standin` (the hint, `!getitem` and `!release`), `ap_enemies_standin` (a fight's lineup from the enemy randomizer) and `ap_page_crawl` (the Start menu page). The group `ap_open` (written by `tools/port/ap_open_check.py --scenarios`) plays chapters in any order: each chapter's way in with exactly the apworld's smallest set of items for it from the stand-in server, other chapters done first and out of order (`ap_open_way_ch1` to `ch8`); a seed whose goal is three Crystal Stars of chapters 5, 2 and 6, reported and opening the Thousand-Year Door (`ap_open_seed_goal`); each option (`ap_open_option_westside`, `_lens`, `_palace_skip`, `_intermissions`); and each way the game is changed for (`ap_open_hooktail_stones`, `ap_open_keelhaul_pipe`, `ap_open_grotto_skull_gem`, `ap_open_moon_goldbob`, `ap_open_scene_place`). Without the mod: `ap_native_scene_place_given` (Flurrie's place given in Boggly Woods by the apworld's rule, its item the game's to give), `ap_native_option_holds` (*Skip Cutscenes* and Fast travel held for the session) and `ap_native_blue_pipes_off` (*Blue Pipe Warp* off: tik_16's switches aren't there). `ap_papercut_standin` (the stand-in's `--game "Paper Cut"`) joins a slot of Paper Cut's own world: refused as TTYD, connected as Paper Cut, a mode and a Mushroom received, the prologue's achievement sent.

The group `ap_real` plays the same client against Archipelago's own server (`MultiServer.py` from its source release, run with Python, with the TTYD apworld and Paper Cut's own packed as an .apworld), not the stand-in: each row starts the server on a seed made beforehand (`tools/port/ap_real_server.py`; the rig that holds Archipelago, the apworlds and the seeds is the folder `ap-rig` beside the checkout, or `$AP_RIG`: downloaded by a person once, never by a test, never committed; a row is skipped without it) and, where it needs another player, a peer (`tools/port/ap_real_peer.py`, standard library only). The rows: `ap_real_connect` (the starting items, a find sent), `ap_real_hint`, `ap_real_peer_finds`, `ap_real_deathlink_in` and `_out`, `ap_real_reconnect` (the server stopped and started again), `ap_real_goal_shadowqueen`, `_bonetail`, `_crystalstars` and `_recipes`, `ap_real_alloptions`, and Paper Cut's own world: `ap_real_papercut`, `_peer` and `_goal`.

| Variable | Effect |
|---|---|
| `TTYD_AP_SERVER` | the server for this run (with no seed file: the server's seed) |
| `TTYD_AP_SLOT` | the slot for this run, with no seed file |
| `TTYD_AP_SOCKET` | `mbedtls`: the Mbed TLS socket on Windows too |
| `TTYD_AP_THEN` | `FRAMES ws://...`, `FRAMES leave` or `FRAMES use`: that many frames after connecting (or failing to) in a file, another room joined, Disconnect, or "Use this file for the slot" |
| `TTYD_AP_ASK` | `1`: a run started on a map (`TTYD_MAP`) asks whose its file is, as a player's file does (otherwise it is the slot's) |
| `TTYD_AP_FILE_ANSWER` | headless: the answer to that question, `yes` or `no`; `wait`: left waiting, as under an open menu (none: no answer) |
| `TTYD_AP_HOLD_MS` | `65000` or `70000@600`: the game stands still that long at its first look at the connection, or at its 600th |
| `TTYD_AP_SAY` | once connected, these server commands (`;` between them), as the Start menu page's rows send them |
