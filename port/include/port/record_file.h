#ifndef PORT_RECORD_FILE_H
#define PORT_RECORD_FILE_H

/* A save file's own record beside the memory card (<user>/<kind>/<game id>/file<N>.txt: stats_pc.c,
 * sticker_pc.c, pm64_food_pc.c, area_maps_pc.c; achievements_pc.c keeps its own the same way), kept so
 * nothing in it is ever lost (a player's report, 0.6.0 EU Android: records reset every so often):
 *  - written whole (port/file_write.h), then the same again as "<record>.prev", its backup; written quick (not
 *    synced), the record before it becomes the backup instead, so a power cut never empties both;
 *  - read from the backup when the record is gone, empty, cut short (a line without its end) or has no
 *    "name=" line, the damaged one kept aside as "<record>.damaged";
 *  - a record under another player name is kept as the file's (the caller reads it whatever its name);
 *  - a new game begun in the slot, which starts a record of its own, sets the old one aside as
 *    "<record>.old" (never written over by a smaller one);
 *  - a record that is there but can't be read as its file is loaded (another program holds it, a cloud folder's file
 *    that isn't on this device) is no missing one: nothing is written over it (nor over its backup) until it has been
 *    read, and then what was counted meanwhile is added to it.
 * The lines go to stdout as "[record] ...", what (e.g. "stats") naming the kind. */

#include <stdio.h>

#ifdef __cplusplus
extern "C" {
#endif

/* a record that couldn't be read as it was asked for can be now: f is it (closed by the caller), path what it was asked
   for as. Its lines go into what is counted by now, which is then written; nothing when path is another file's by now */
typedef void (*PortRecordAgain)(FILE* f, const char* path);

/* the record (or its backup) to read, NULL none; a damaged one is set aside and its backup read. One that is there and
   can't be read is waited for (a fifth of a second), then NULL too, and again is called once it can be (the last one
   asked for by each again only). *otherName (when given): the name in it, if not name ("" when it is, or none) */
FILE* portRecordOpen(const char* path, const char* name, const char* what, char* otherName, size_t otherCap,
                     PortRecordAgain again);

/* the first part of it, for a record read some other way: 1 when it can't be read now (again is called later) */
int portRecordBusy(const char* path, const char* what, PortRecordAgain again);

/* path (or its backup, where that is what there is) is such a one, not read yet */
int portRecordHeld(const char* path);

/* each frame (practice_pc.c): the records that couldn't be read, tried again once a second */
void portRecordFrame(void);

/* portFileWriteOpen(path, "w") for a record: one that couldn't be opened has its next write synced, as one that
   couldn't be written (what it has to catch up on may be minutes old) */
FILE* portRecordWriteOpen(const char* path);

/* portFileWriteClose and then the backup (quick: the record there before made the backup, then
   portFileWriteCloseQuick): 1 written, 0 not (a full disk, a file held: to be tried again, never taken for done) */
int portRecordWriteClose(FILE* f, const char* path, int quick);

/* A record that couldn't be written (a full disk, another program holding it) is still owed: again is called every
   second while the file is in play (portRecordOwedFrame, practice_pc.c) until its write goes well (again's own failure
   owes it once more), and as the app goes to the background, quits or restarts (portRecordOwedNow, portResumeFlush).
   portFileRecordsFlush asks one last time before the slot's files change hands (portRecordOwedLast).
   portRecordOwedDevice: the same for a list that is the device's and no save file's (a maker's list, a mode's bests): owed
   until it is written, at the title and whatever file is loaded (file: one is in play, else those alone) */
void portRecordOwed(void (*again)(void));
void portRecordOwedDevice(void (*again)(void));
void portRecordOwedNow(void);
void portRecordOwedFrame(int file);
void portRecordOwedLast(void);

/* a new game in the slot: the record (and its backup) set aside as "<record>.old" */
void portRecordSetAside(const char* path, const char* what);

/* the record's backup's path, "<record>.prev" */
void portRecordBackupPath(const char* path, char* out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif
