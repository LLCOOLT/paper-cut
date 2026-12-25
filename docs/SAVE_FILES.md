# Save files

The memory card has four files, as on the GameCube. Paper Cut keeps every save beyond those four in a library of its own, and can give each file its own settings. The card stays the GameCube's `.gci`, so it still moves to and from Dolphin. Code: `port/settings/features/save_files.cpp`, `port/src/common/cardsave_pc.c`, `port/src/common/save_info_pc.c`.

## The library (Saves > Saving > Save files)

With **Keep every save file** on (the default), each save the game writes into one of the card's files is also copied to the library:

    <user>/Save files/<JAP|USA|EUR>/<id>/save.bin    the file's slot, as on the card (0x4000 bytes)
                                         info.txt    name=<the name you gave it>
                                         thumb.bmp   the picture as shown when it saved

The list shows each file's picture, name (the one typed at New Game, or one you give it with **Rename**), chapter, Mario's level, play time, who played it (Mario or Luigi), when and on which map it was saved, and which of the card's files holds it now.

- **Play in that file** puts a library file into the card file chosen in **Play in** (File 1 to 4). Whatever save was there is added to the library first, and the card is backed up as for any change (Saves > Backups and sync > Restore a backup). While the game runs, the card is written once the game isn't writing it and the game starts again, as Restore does; on a phone or tablet, from the launcher.
- **Add the card's saves to the library** copies in the card's saves the library doesn't have yet (a card from Dolphin, say).
- **Delete** (pressed twice) removes a file from the library only; a save that is also on the card stays there.

The file's id is what ties a card file to its library entry: a file loaded and saved again, by a Save Block or by autosave, updates its own entry; only a copy (the file select's Copy, a library file put into a second file) gets a new one. Before 0.7.1 every autosave gave the file a new id, so a library from then can have several entries of one file: they are kept, and can be deleted one by one. It is kept in the card file itself (below), so it goes with the card.

## Settings per save file

With **Settings per save file** on (the default), these are saved with each file at each save and set again when that file is loaded:

- the difficulty and its custom enemy HP and attack, the action-command assists, Retry on Game Over;
- many of the Helpers tab's settings (Fast travel, Storage at every Save Block, Battle pop-ups, Partners never at 0 HP, Badge loadouts and the like), Stat caps, Coins and Star Points from battles, New Game+, and every rule on Adventure > Remake rules;
- Play as, Mirror mode and Director's Cut (what a new file is started with);
- the challenge rules and the Remix rules.

Display, sound, controls and everything else stay the same for every file. A file saved before this, or saved on a GameCube or in Dolphin, has none: loading it leaves the settings as they are. A save put in place without the card (quick resume, the save warps) keeps the settings as they are, too. `<user>/settings_of.txt` says whose they are (the id of the file last loaded or first saved): a Continue whose file is another sets that file's own again. When that can't be written (a full disk), the last note becomes `settings_of.txt.old`: whose they are isn't known, and a Continue sets its file's own. What was changed since the file's last save is in `<user>/Save files/<region>/settings_since_save.txt` until the card itself has it.

## A file with a randomizer of its own

A file keeps the randomizer (or Archipelago seed file) it was started with, and both apply only as the game starts. Loading a file whose own isn't this start's writes `<user>/Save files/<region>/next_run.txt` and starts the game again for it; on a phone or tablet, which can't, you're asked to close the app and open it again, and may play on first. The next start plays that randomizer and loads the file's newest play as it is then: the save Continue or a crash-safe snapshot had chosen, the quick resume save written since, or the card's save. Never a copy from the time it was asked for. When the card's file has moved on elsewhere meanwhile, nothing loads by itself: you pick, and Continue asks.

## Save sync (a folder, or iCloud Drive)

What is done with each card file goes by what both copies had when they last matched (`<user>/sync_folder_state.txt`), never by their dates alone. A save made here goes to the folder; one made on another device comes here as the game starts. When both changed, or they never matched (sync just turned on, another folder chosen), nothing is written until you have said which to keep, at the next start. The copy that is replaced is kept first, as `<user>/Backups/<region>/<name> (sync folder) <date>.gci`: Saves > Backups and sync > Restore a backup lists it with that mark, and the ordinary backups never push it out (the newest twenty stay). Without that copy nothing is replaced. Code: `port/src/aurora/save_sync_aurora.c`, with `folder_sync_aurora.c` (Windows, Linux) and `port/apple/cloud_apple.m`; `port/android/native/folder_sync_android.c` has its own, by the same rules. Test: `save_sync_test`.

## A copy for another release (Saves > Copy a save to another release)

The copy is a file of its own: its settings, its Legend mark and the co-op players' levels go with it, its id doesn't (its first save there gives it one). A file played with a randomizer is left out, and the page says so: a seed's places are those of the release it was made in, and without the seed the things it moved are nowhere. The file here is left as it is.

## A chapter played again, and the shared storage

Two features keep part of a file beside the card, and the save itself says which (saved flags past the game's own, `port/include/port/save_words.h`):

- **Chapter select** keeps the finished story in `chapter_replay_<slot>.bin`. A save made in the chapter has the chapter and the file's own number, which the kept story has too, so however it is loaded (the file select, Continue, another file's slot) the replay goes on and the finished story comes back at its end, and never into another file. The kept story isn't deleted at the end: until the next save, the file's last one is still in the chapter. Each replay keeps its story under the file's next number; while the card's save still needs the one before, that stays beside it (`chapter_replay_<slot>.other.bin`, which goes into Save files and into a copy with it). A save whose very own kept story is gone gets the same file's nearest later one, never an older one: on another device, where the file was replayed before, the game says that the finished story isn't there. A finished file that 0.7.0 left in a chapter's story gets it back as it is loaded, when its kept story is still there; the card as it was is first copied to `<user>/Kept saves/<region>/`.
- **Shared storage** keeps its box in `shared_storage_<us|jp|eu>.txt`, with a number and a revision. A save has both as of its stored items: with the box's newest revision its list is taken (Continue, a session online, another device), with an older one the box's. A save that comes back from a device with a box of its own brings what changed there since its last save here, once. A file whose id 0.7.0 changed is known by its list being the box's; where more than one place in the box could be its own, it gets a new one and none is taken. The box from before 0.7.1 is kept once as `shared_storage_<us|jp|eu>.txt.070`.

## What is kept for a file outside its save

Some things Paper Cut keeps don't fit in the save, so each is a file beside it in the user folder, named by the card's file number (1 to 4): the achievements, the lifetime stats, the Album, the Scrapbook with its pictures and postcards, the challenge seals, the stickers, the area maps, the Paper Mario dishes cooked, the Tattle Log's counts, the shops seen, the recap's date, the loadouts and tracks heard, the Journal's pins and a chapter replay's kept story. `slotRecords` in `save_files.cpp` is the list; anything new that is kept by the file's number belongs in it.

- **Only while a file is played.** The game's opening storybook runs as ordinary play with the story at 0 and no file loaded, at each start that doesn't skip it and after a wait at the title. Up to the first 0.7.1 playtests that was taken for a new game in File 1, and its Album was written over. Everything that keeps or counts something asks `port/include/port/file_in_play.h` now.
- **They follow the save.** `<user>/Save files/<region>/record_owners.txt` says which save's (by its id) the records of each of the four files are. A file put in from the library, copied, erased, replaced by a co-op copy or changed with the card outside the game takes its records with it: the ones of the save that leaves are kept in its library entry's `slot` folder and come back with it. A save whose id is another but whose player's name is the same, with nothing kept for it, keeps the records there (older versions changed the id at autosaves), and a copy goes under the id before. Both files' records are made ready before any is put in place; a move the program was ended in, or that another program held up, goes on at the next load or start (`<user>/Save files/<region>/moving.txt`). One that still can't go as a new game starts, and all that go with the disk full (a new game's, a copy's, an erase's), is set aside beside itself as `<record>.<id>.out`, which takes no room; it goes into its entry as soon as that can be, or back into the slot when the slot is still that save's. After going back to 0.7.0, which moves some of the records itself, and updating again, the records in a slot are taken for the save's on the card there when that release moved them (it kept some in an entry after `record_owners.txt` was last written; `keeping.txt` is there while this version does the same, so a program ended just then isn't taken for that release); and a save put in from the library is refused before the card is touched when its records, or the card's newer save, can't be kept.
- **A save warp only borrows File 4.** Its save (Settings, Saves > warps, a practice state) plays as File 4 under the id it has. With a real File 4 on the card, that file's records wait in its library entry meanwhile, autosave leaves the card alone, and Continue (the `copy=1` line beside quick resume's save and the crash-safe snapshots) comes back to that play, still borrowed. An older release's quick resume save or snapshot of File 4 has no such line: when its id isn't the card's File 4's, it is borrowed too, and a notice says that autosave is off. A save the player makes at a Save Block goes over File 4, and is File 4 from there on; when another of the card's files has its id (the one the warp was made of), it gets an id of its own with that save, as a copy does.
- **A new game** starts its own; the old ones are set aside as `<file>.old` (the Scrapbook's as `old_...` in its folder). Nothing is deleted.
- **Backups.** Most are written whole and then again as `<file>.prev`, read when the first is missing or damaged (`port/include/port/record_file.h`).

The Album also takes what the game itself remembers: badges found, dishes cooked, the places' pick-up flags, and for the key items the story hands over, the story's own step. So a finished file with no Album shows those at once. Items picked up and used that nothing else remembers can't be brought back. With a randomizer or Archipelago seed only the badges, dishes and stickers count, since places and scenes give other things.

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
