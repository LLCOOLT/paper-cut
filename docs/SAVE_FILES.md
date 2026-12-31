# Save files

The memory card has four files, as on the GameCube. Paper Cut keeps every save beyond those four in a library of its own, and can give each file its own settings. The card stays the GameCube's `.gci`, so it still moves to and from Dolphin. Code: `port/settings/features/save_files.cpp`, `port/src/common/cardsave_pc.c`, `port/src/common/save_info_pc.c`.

## The library (Saves > Saving > Save files)

With **Keep every save file** on (the default), each save the game writes into one of the card's files is also copied to the library:

    <user>/Save files/<JAP|USA|EUR>/<id>/save.bin    the file's slot, as on the card (0x4000 bytes)
                                         info.txt    name=<the name you gave it>
                                         thumb.bmp   the picture as shown when it saved

The list shows each file's picture, name (the one typed at New Game, or one you give it with **Rename**), chapter, Mario's level, play time, who played it (Mario or Luigi), when and on which map it was saved, and which of the card's files holds it now.

- **Play in that file** puts a library file into the card file chosen in **Play in** (File 1 to 4). Whatever save was there is added to the library first (as a file of its own when the library's copy of that file is another play of it saved more often: an older card put back and played on with **Keep every save file** off), and the card is backed up as for any change (Saves > Backups and sync > Restore a backup). While the game runs, the card is written once the game isn't writing it and the game starts again, as Restore does; on a phone or tablet, from the launcher.
- **Add the card's saves to the library** copies in the card's saves the library doesn't have yet (a card from Dolphin, say); a save from there has no id until it is saved here, and is known by being the very same save.
- **Delete** (pressed twice) removes a file from the library only; a save that is also on the card stays there.

The file's id is what ties a card file to its library entry: a file loaded and saved again, by a Save Block or by autosave, updates its own entry; only a copy (the file select's Copy, a library file put into a second file) gets a new one. Before 0.7.1 every autosave gave the file a new id, so a library from then can have several entries of one file: they are kept, and can be deleted one by one. It is kept in the card file itself (below), so it goes with the card.

Two saves can have one id and be two plays of the file: an older card put back, or one taken to another device, each played on. Every save's block says what it went on from (`from=`: the save each load of the file began with, by its count and time, the last 40, and the one just before), so the library knows: a save that went on from the one there goes over it; else the one there is first kept as a file of its own, with its records and its name. The same goes for the card's save when a save warp is saved over it, or it's erased or begun over. For saves of releases up to 0.7.1, which have no such line, the one saved less often and played less counts as the earlier one.

## Settings per save file

With **Settings per save file** on (the default), these are saved with each file at each save and set again when that file is loaded:

- the difficulty and its custom enemy HP and attack, the action-command assists, Retry on Game Over;
- many of the Helpers tab's settings (Fast travel, Storage at every Save Block, Battle pop-ups, Partners never at 0 HP, Badge loadouts and the like), Stat caps, Coins and Star Points from battles, New Game+, and every rule on Adventure > Remake rules;
- Play as, Mirror mode and Director's Cut (what a new file is started with);
- the challenge rules and the Remix rules.

Display, sound, controls and everything else stay the same for every file. A file saved before this, or saved on a GameCube or in Dolphin, has none: loading it leaves the settings as they are. A save put in place without the card (quick resume, the save warps) keeps the settings as they are, too. `<user>/settings_of.txt` says whose they are (the id of the file last loaded or first saved): a Continue whose file is another sets that file's own again. When that can't be written (a full disk), the last note becomes `settings_of.txt.old`: whose they are isn't known, and a Continue sets its file's own. What was changed since the file's last save is in `<user>/Save files/<region>/settings_since_save.txt` until the card itself has it.

A save warp plays on the settings there are, too: what its save has otherwise is kept as changed since that save, so its Continue has them again when another file was played between.

A daily seed and Console-accurate mode put other settings in place of the player's and keep his (`<user>/daily_before.txt`, `<user>/console_accurate.txt`, each with the id of the file they are of). A file saved meanwhile keeps its own: as changed since its last save, else as its last save has them, else as kept there. Only a file begun on the day's settings has the day's. Put back, they are nobody's change, and a file played then gets its own, not those of the file played before. The kept ones go once `settings.txt` has them.

## A file with a randomizer of its own

A file keeps the randomizer (or Archipelago seed file) it was started with, and both apply only as the game starts. Loading a file whose own isn't this start's writes `<user>/Save files/<region>/next_run.txt` and starts the game again for it; on a phone or tablet, which can't, you're asked to close the app and open it again, and may play on first. The next start plays that randomizer and loads the file's newest play as it is then: the save Continue or a crash-safe snapshot had chosen, the quick resume save written since, or the card's save. Never a copy from the time it was asked for. When the card's file has moved on elsewhere meanwhile, nothing loads by itself: you pick, and Continue asks. A recording is your own play here too: a file loaded in one, or after it, is started again for the same way (the recording is saved first), and a recording from where you are starts in the run of the file you play. When `next_run.txt` can't be written (a full disk) you're told that the file plays without its own.

## Continue and the crash-safe snapshots

Before the card's file goes under an older play, the game asks: when the card has another save of it than quick resume was made after, and when another device saved the file after a crash-safe snapshot was made. A snapshot whose file in that slot has another id now plays as File 4, a copy, and that file stays as it is: nearly always it is another file. After a release before 0.7.1 was gone back to, whose every autosave gave a file another id, it may be the snapshot's own file played on; nothing tells the two apart for certain, and as a copy neither is lost. A snapshot of a file that had no id yet (from a GameCube) is known by that save's time and count, which the file's first save here keeps in its block (`was=`). While another program holds the save, the words beside it or the memory card's file, the title says so and waits: whether to ask can't be known before.

## Save sync (a folder, or iCloud Drive)

What is done with each card file goes by what both copies had when they last matched (`<user>/sync_folder_state.txt`), never by their dates alone. A save made here goes to the folder; one made on another device comes here as the game starts. When both changed, or they never matched (sync just turned on, another folder chosen), nothing is written until you have said which to keep, at the next start. The copy that is replaced is kept first, as `<user>/Backups/<region>/<name> (sync folder) <date>.gci`: Saves > Backups and sync > Restore a backup lists it with that mark, and the ordinary backups never push it out (the newest twenty stay). Without that copy nothing is replaced. A copy in the folder that isn't whole (still arriving, or cut off) is left there and never brought, nor is a sync app's extra copy (`... (1).gci`); one that stays cut for ten minutes no longer holds this device's next save back. On Android you are also asked before a newer save from another device takes this one's place. Code: `port/src/aurora/save_sync_aurora.c`, with `folder_sync_aurora.c` (Windows, Linux), `port/apple/cloud_apple.m` and `port/android/native/folder_sync_android.c`. Tests: `save_sync_test`, `folder_sync_android_test`.

## A copy for another release (Saves > Copy a save to another release)

The copy is a file of its own: its settings, its Legend mark and the co-op players' levels go with it, its id doesn't (its first save there gives it one). A file played with a randomizer is left out, and the page says so: a seed's places are those of the release it was made in, and without the seed the things it moved are nowhere. The file here is left as it is.

## A chapter played again, and the shared storage

Two features keep part of a file beside the card, and the save itself says which (saved flags past the game's own, `port/include/port/save_words.h`):

- **Chapter select** keeps the finished story in `chapter_replay_<slot>.bin`. A save made in the chapter has the chapter and the file's own number, which the kept story has too, so however it is loaded (the file select, Continue, another file's slot) the replay goes on and the finished story comes back at its end, and never into another file. The kept story isn't deleted at the end: until the next save, the file's last one is still in the chapter. Each replay keeps its story under the file's next number; while the card's save still needs the one before, that stays beside it (`chapter_replay_<slot>.other.bin`, which goes into Save files and into a copy with it). A save whose very own kept story is gone gets the same file's nearest later one, never an older one: on another device, where the file was replayed before, the game says that the finished story isn't there. A finished file that 0.7.0 left in a chapter's story gets it back as it is loaded, when its kept story is still there; the card as it was is first copied to `<user>/Kept saves/<region>/`.
- **Shared storage** keeps its box in `shared_storage_<us|jp|eu>.txt`, with a number and a revision. A save has both as of its stored items: with the box's newest revision its list is taken (Continue, a session online, another device), with an older one the box's. The box's file also says what each save changed in it (`did=...`, the last 128): when an earlier state of a file is loaded (a backup, the crash screen's older snapshot, a save cut off halfway), what that very file stored or took out after it is undone, so an item is neither there twice nor gone. The box's file and the card are written one after the other and either may fail (a full disk, another program, the game ended in between): as the box is read it is held against the card's saves (`settle`, `shared_storage_pc.c`), a change whose save never came to the card is undone, a save newer than the box is the box, and a box that couldn't be written is kept in memory and written again. A save that comes back from a device with a box of its own brings what changed there since its last save here, once. A file whose id 0.7.0 changed is known by its list, as it was last saved on this device, being the box's (one never saved here is from another device and joins, even with the same items); what it changed on another device since that save is made on the box; where more than one place in the box could be its own, it gets a new one and none is taken. The box from before 0.7.1 is kept once as `shared_storage_<us|jp|eu>.txt.070`.

## What is kept for a file outside its save

A replay played back and a race against its ghost begin from the recording's save, with a memory card in a folder of its own. Nothing of their game is written to the player's files: not his records, Save files, settings, shared storage or quick resume (`portReplayApart`, `port/include/port/replay.h`). A recording is his own game.

Some things Paper Cut keeps don't fit in the save, so each is a file beside it in the user folder, named by the card's file number (1 to 4): the achievements, the lifetime stats, the Album, the Scrapbook with its pictures and postcards, the challenge seals, the stickers, the area maps, the Paper Mario dishes cooked, the Tattle Log's counts, the shops seen, the recap's date, the loadouts and tracks heard, the Journal's pins and a chapter replay's kept story. `portrec::list` in `save_records.cpp` is the list; anything new that is kept by the file's number belongs in it.

- **Only while a file is played.** The game's opening storybook runs as ordinary play with the story at 0 and no file loaded, at each start that doesn't skip it and after a wait at the title. Up to the first 0.7.1 playtests that was taken for a new game in File 1, and its Album was written over. Everything that keeps or counts something asks `port/include/port/file_in_play.h` now.
- **They follow the save.** `<user>/Save files/<region>/record_owners.txt` says which save's (by its id) the records of each of the four files are. A file put in from the library, copied, erased, replaced by a co-op copy or changed with the card outside the game takes its records with it: the ones of the save that leaves are kept in its library entry's `slot` folder and come back with it. A save whose id is another but whose player's name is the same, with nothing kept for it, keeps the records there (older versions changed the id at autosaves), and a copy goes under the id before; not one whose story hasn't begun, a new game. Both files' records are made ready before any is put in place; a move the program was ended in, or that another program or a full disk held up, goes on as soon as it can: tried again every second, and at the next load or start (`<user>/Save files/<region>/moving.txt`). Until then the file being played has its records read where they are and written beside the slot's (`besideFile` in `save_files.cpp`, asked by the calls of `port/include/port/file_pc.h`), so it never adds to the other file's. One that still can't go as a new game starts, and all that go with the disk full (a new game's, a copy's, an erase's), is set aside beside itself as `<record>.<id>.out1`, which takes no room and is always the file's newest (one a release up to 0.7.1 left is named `.out`, and goes by its time); it goes into its entry as soon as that can be, or back into the slot when the slot is still that save's. After going back to 0.7.0, which moves some of the records itself, and updating again, the records in a slot are taken for the save's on the card there when that release moved them (it kept some in an entry after `record_owners.txt` was last written; or it saved the card's file with a save warp's records in the slot; `keeping.txt` is there while this version does the same, so a program ended just then isn't taken for that release); and a save put in from the library is refused before the card is touched when its records, or the card's newer save, can't be kept.
- **A record that can't be written** (a full disk, a file another program holds) is tried again every second while the file is played, and once more before its slot's files change hands (`portRecordOwed`, `port/include/port/record_file.h`).
- **A save warp only borrows File 4.** Its save (Settings, Saves > warps, a practice state) plays as File 4 under the id it has. Its records are its own, under `c0` and that id: they start as a copy of what that save's file has, and what the warp wins isn't that file's. Once saved it is a file like any other, and a snapshot from before that save is the same file (`became.txt` in that entry). With a real File 4 on the card, that file's records wait in its library entry meanwhile, autosave leaves the card alone, and Continue (the `copy=1` line beside quick resume's save and the crash-safe snapshots) comes back to that play, still borrowed. An older release's quick resume save or snapshot of File 4 has no such line: when its id isn't the card's File 4's, it is borrowed too, and a notice says that autosave is off. A save the player makes at a Save Block goes over File 4, and is File 4 from there on; when another of the card's files has its id (the one the warp was made of), it gets an id of its own with that save, as a copy does.
- **A new game** starts its own; the old ones are set aside as `<file>.old` (the Scrapbook's as `old_...` in its folder). Those of a slot whose owner isn't known yet, a file erased in a release before 0.7.1, are set aside as they are, all of them, as `<record>.bak`. Nothing is deleted.
- **The area maps' copy of a save.** A load from the file select reads the places as of the card's save (`file<N>.saved.txt`), so those seen after it and lost with a Game Over don't count. 0.6.0's autosave didn't write that copy. One without the line `s 1` (any release up to 0.7.2's second playtest) has the whole record's places added at the load.
- **Android's own backup** keeps the saves, records and settings, and leaves out the caches, discs, mods and copies (`backup_rules.xml`, `data_extraction_rules.xml`): over 25 MB Google keeps nothing at all.
- **Backups.** Most are written whole and then again as `<file>.prev`, read when the first is missing or damaged (`port/include/port/record_file.h`).

The Album also takes what the game itself remembers: badges found, dishes cooked, the places' pick-up flags, and for the key items the story hands over, the story's own step. So a finished file with no Album shows those at once. Items picked up and used that nothing else remembers can't be brought back. With a randomizer or Archipelago seed only the badges, dishes and stickers count, since places and scenes give other things.

## Records that go with a save

Three routes take a save off this device, and its files' records (above) go with it on each (`port/settings/features/save_records.h`):

| Route | Where the records are |
| --- | --- |
| Export saves > Export with achievements, then Import saves | in the one `.sav` file: a memory card image with the save, and the records as a second file on that card (`PCRE01`, `papercut_records`). Paper Cut 0.6.0 and later import it as the save it holds |
| Send saves, then Receive saves | `/<token>/records/<name>`, which only a receiver from 0.7.2 on asks for ([SAVE_TRANSFER.md](SAVE_TRANSFER.md)) |
| Back up everything, then its Restore | `records.bin` beside each card in the backup, with the Scrapbook too |

**Export .gci** and **Export a memory card image (.raw)** are the save alone, byte for byte as before.

- **Matched to the save, not to its place.** Each file's records are under its save's id and a hash of that very save, so they find it in any of the card's files; a save with no id (from a GameCube) goes by the hash.
- **What came replaces what is here.** The card replaced goes to the dated backups first, as always, and its files' records beside it (`<user>/Backups/<region>/<name> <date>.records`): Restore a backup brings both back. The records of a save that leaves are also in its library entry's `slot` folder. Of the same file, the kinds of record that were here become `<record>.old` in that folder. When the library has another play of the file, further on, it stays there as a file of its own with its records.
- **The very same save put over itself** (its own export, a backup of it) may have been played on without a save since: the achievements, the Album and the places are then what either has, and the rest stays as it is here.
- **When none came** (a `.gci`, an export, backup or sender from before 0.7.2) or they are damaged, the save comes in alone and never takes over the records of the one before it: those are set aside with its backup and in its own entry. A save of the same file as the one it replaces keeps that file's own records.
- **Done as its release starts.** The card is written first and `<user>/Save files/<region>/arriving.bin` says what came for which file; that release's next start (at once from the launcher, for the running one) moves the records with the same steps as any file's (`arrivalMoveOn`, `save_files.cpp`). Each step can be done again, so a program ended halfway goes on with it.
- **From outside, so not trusted.** A pack is read whole or not at all: its size (6 MB at most, 256 KB a record), its checksum, four files at most, ids of digits and a-f. A record goes by a name from the list above, never by a path; an unknown name is left out, a text holding a zero byte refuses the pack. The save is written the same either way.

Not carried: the Scrapbook, by Export and Send (its pictures are megabytes, and pictures from elsewhere would have to be read); it does go with Back up everything, and one here stays with its file. What isn't one file's: the settings, the shared storage's box (a save has its own list of it), chapter times, replays and ghosts. The save itself has its own settings in its block.

Tests: `save_records_test` (damaged, cut and made-up packs), `tools/port/save_routes.py` and its rows `save_routes_*` (each route between two devices through the pages' own buttons, US and EU, and with an older release's program: `--old`).

## A copy for Dolphin or a GameCube (Saves)

Paper Cut's own items (the badge set's, the badge maker's, Zess T.'s new dishes) have ids past the end of the GameCube game's item table, so that game can't read a save holding one. **Make the copy** writes each card that has a save of this game to

    <user>/For Dolphin/<JAP|USA|EUR>/01-G8Mx-mariost_save_file.gci

with those items sold, in every slot that verifies: each for the coins a shop pays for it (Mario's coins stop at 999), held, stored or worn; a worn one is taken off, and Mario's HP, FP and BP and the partners' HP are worked out again as the game does when a badge comes off. The checksums are made again, so the GameCube game and Dolphin read the copy as an ordinary save. The card here is left as it is. Send saves to another device offers the same copy as a second link on its page, for a card that has such items (docs/SAVE_TRANSFER.md). Code: `portSaveDolphinSafe` in `port/src/common/save_convert_pc.c`.

## Paper Cut's block in the card file

The id, the character and the file's settings are a few lines of text in each slot's last part, which the game neither fills nor checksums (offset 0x3800 of the 0x4000-byte slot, before the slot's version, size and checksums):

    pcx1
    id=<16 hex digits>
    char=mario
    s.difficulty=1
    ...

The GameCube and Dolphin ignore it, and a save they write has none. Because it is part of the card's bytes, it goes wherever the card goes: online co-op's setup sends the host's card to the guest, and both games load the file, with its settings, in the same frame; the save transfer and the backups carry it too.

A file made on a seed with a plan (Randomizer, Plan your own) has the plan there too, as the last line, `plan=<its id>:<place>.<item>,...` (`port/archipelago/rando_plan_block.h`): the seed can't be made without it, so the file plays the same on another device. It is written whole or not at all. A long plan has no room there (the block is about 2 KB); then, and for a file saved before this, the file select asks for the plan code where the plan isn't on the device.
