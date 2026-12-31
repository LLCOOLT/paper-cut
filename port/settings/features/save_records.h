// What Paper Cut keeps of a save file beside the save (its achievements, the places it has visited...: portrec::list),
// put in one piece to go along with a memory card's save: exported, sent to another device, in a whole backup, and kept
// beside the dated backup of a card that was replaced (docs/SAVE_FILES.md, "Records that go with a save").
//
// A pack is one card's: each of its four files by its save's id and a hash of the save, with that file's records under
// the names a file has them by in the library (slotRecords' "kept"). It comes from outside, so it is read as such: its
// size, checksum, names and text are checked (read), nothing in it is a path, and one that isn't whole is no pack.
//
// Arriving: a card written with a pack leaves <user>/Save files/<JAP|USA|EUR>/arriving.bin, and the records go to their
// files as that release next starts, or at once when it is this one (save_files.cpp, arrivalMoveOn).
#pragma once

#include "port/save_files.h"

#include <cstdint>
#include <map>
#include <string>
#include <vector>

namespace portrec {

// The records kept beside the card by its file's number (0-3): their place in the user folder, then their name in the
// library's entry (<id>/slot/). They leave the card with the save that goes to the library and come back with it, so a
// file put in place never takes over (or resets) the records of the one it replaces.
struct Record {
  std::string path, kept;
  bool folder = false; // (its files, no folders in it)
};
std::vector<Record> list(char release, int file);

// A save file's id as its block has it (cardsave_pc.h): digits and a-f alone, so it is a folder's name and nothing else
bool validId(const std::string& id);
// What a save with no id (from a GameCube or Dolphin, not saved here yet) is known by: made from the save itself, so its
// records put aside are found again as long as the card's is that save (a new id's first digits are its time: "01")
std::string unnamedId(const uint8_t* image);
// A file's save in the card file: the newer of its two copies that can be read, as the game takes them (cardmgr.c's
// portCardNewerCopy: a save cut off between the two leaves one behind). nullptr: none there, or neither can be read
const uint8_t* cardSave(const std::vector<uint8_t>& gci, int file, PortSaveInfo* info = nullptr);

struct File {
  int slot = 0;       // the card's file (0-3)
  std::string id;     // its save's (validId, or unnamedId's; "" no save there)
  uint64_t image = 0; // a hash of the save (0 none)
  bool has = false;   // its records are here
  std::map<std::string, std::vector<uint8_t>> records; // by their kept names; a picture's is "scrapbook/<name>"
  std::string was, wasName; // (arriving.bin's: the save that was in its place, and its player's name)
  uint64_t wasImage = 0;    // (and its hash: the very same save put over itself has the records of both)
};
struct Pack {
  char release = 0;
  std::vector<File> files;
};

// the save files of a release's card as they are now with their records. pictures: the Scrapbook too
Pack gather(char release, const std::vector<uint8_t>& gci, bool pictures);
// gci's file slot, with the records came has of that very save, or of that file (its id), wherever it was there
File match(const std::vector<uint8_t>& gci, int slot, const Pack* came);
bool any(const Pack& pack); // (has it any records at all?)

std::vector<uint8_t> write(const Pack& pack);
// False when it isn't a whole, sound pack. pictures: one of this device's own whole backups, which has the Scrapbook too
bool read(const uint8_t* data, size_t size, Pack& pack, bool pictures = false);
constexpr size_t kMaxPack = 6u << 20; // (without pictures)

std::string arrivingPath(char release); // (<this>.new until the card is written)

} // namespace portrec

// The records in arriving.bin to their files now, if it is this release's and no file is played (save_files.cpp)
void portSaveRecordsArrived();

// name (release's card) written as portSavesWriteFile, taken's files (bit n: file n + 1) with the records that came along
// (came; nullptr or a file it hasn't: none did, and the file replaced keeps its own to itself). The records here
// before are kept first, beside the dated backup of the card (<its name>.records), and restoring that one brings them back.
// later: the caller calls portSaveRecordsArrived itself. (saves.cpp)
bool portSavesWriteWithRecords(char release, const std::string& name, const std::vector<uint8_t>& bytes,
                               const portrec::Pack* came, int taken, std::string& why, bool later = false);

// One file for Paper Cut: a memory card image with the save, and the pack as a file of its own on that card. Every
// release since 0.6.0 imports it as the save it holds. (save_manager.cpp)
std::vector<uint8_t> portSaveAndRecords(const std::vector<uint8_t>& gci, const portrec::Pack& pack);
// its name: "Paper Cut save US 2026-12-30.sav"
std::string portSaveAndRecordsName(char release);

// What is said of a save brought in: its records came, none did, or they were damaged (a constant, for portTr)
enum PortRecordsCame { PORT_RECORDS_NONE, PORT_RECORDS_CAME, PORT_RECORDS_DAMAGED };
const char* portSaveRecordsSaid(int came);
