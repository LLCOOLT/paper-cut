#ifndef PORT_OGG_OPUS_H
#define PORT_OGG_OPUS_H

/* Ogg Opus files (.opus, RFC 7845), for the player's own music and mods' music/ folders (port/include/port/music.h):
 * the Ogg pages read here (port/src/common/ogg_opus_pc.c), the packets decoded by the same reference decoder as the
 * remake's Switch Opus (port/include/port/nx_opus.h). The first logical stream only; channel mapping family 0 (mono,
 * stereo) or 1 (up to 8 channels: the first two are heard). Strict: at most 96 MB, every page and packet checked
 * against the file's size before anything is kept; a file it can't read is refused with why. Pure C, no game state. */

#include <stdio.h>

#include "port/nx_opus.h"

#ifdef __cplusplus
extern "C" {
#endif

/* 1 if the first bytes (at least 4) are an Ogg page's ("OggS"). */
int portOggOpusProbe(const unsigned char* head, size_t size);

/* Reads the whole file f (closed here either way). Its OpusTags comments go to tag (each "KEY=value", len bytes, not
 * terminated; NULL none) for its loop (LOOPSTART, LOOPLENGTH, LOOPEND: in 48 kHz samples, as Opus decodes). The
 * stream reads, seeks and closes with portNxOpusRead / Seek / Close. NULL with why if it isn't one this reads. */
NxOpus* portOggOpusOpen(FILE* f, NxOpusInfo* info, void (*tag)(void* user, const char* text, int len), void* user,
                        char* why, size_t whySize);

#ifdef __cplusplus
}
#endif

#endif
