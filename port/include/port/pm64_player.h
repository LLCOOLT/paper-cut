#ifndef PORT_PM64_PLAYER_H
#define PORT_PM64_PLAYER_H

/* Between the two halves of Paper Mario 64's sound: the archive and the mixer on one side (they find and decode
 * the samples and make the sound), the players on the other (they read the songs and the effects' scripts and say,
 * every audio frame, what each voice does). An audio frame is 184 samples at 32000 Hz (5750 microseconds). */

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PM64_RATE 32000
#define PM64_FRAME 184       /* samples in an audio frame */
#define PM64_FRAME_US 5750   /* its length in microseconds */
#define PM64_SONG_VOICES 24
#define PM64_SONG_TRACKS 16

/* A decoded sample with what belongs to it. The archive's side owns it; it stays until the song is closed. */
typedef struct Pm64Tone {
    const int16_t* pcm;
    int32_t length;             /* samples */
    int32_t loopStart, loopEnd; /* loopEnd 0: no loop */
    int32_t loopCount;          /* -1: for ever */
    int32_t rootCents;          /* the pitch it was recorded at, in cents */
    float rate;                 /* its own sample rate / 32000 */
    uint32_t id;                /* its place in the archive: the same sample, the same number */
} Pm64Tone;

/* The two envelope scripts that go with it. NULL: it has none of its own, the player's standard ones count.
 * limit: the first byte that may not be read any more. */
typedef struct Pm64Shape {
    const uint8_t* attack;
    const uint8_t* release;
    const uint8_t* limit;
} Pm64Shape;

/* What a song is played from. All numbers in the files are big-endian. */
typedef struct Pm64SongFiles {
    const uint8_t* song;      /* the song file, from its first byte */
    uint32_t songSize;
    const uint8_t* drums;     /* the shared drums, 12 bytes each */
    uint32_t drumCount;
    const uint8_t* sounds;    /* the shared instruments, 8 bytes each */
    uint32_t soundCount;
    /* The sample for a bank byte and a patch byte, as they stand in the files; NULL if there is none. Fills shape. */
    const Pm64Tone* (*tone)(void* archive, int bank, int patch, Pm64Shape* shape);
    void* archive;
} Pm64SongFiles;

/* What one voice does in this audio frame. */
typedef struct Pm64Heard {
    /* at the frame's first sample, in this order */
    uint8_t stop;      /* it falls silent at once */
    uint8_t start;     /* tone begins at its first sample, from silence */
    uint8_t aim;       /* level, pan, reverb and ramp are new: glide there (always set with start) */
    /* then, over this same frame */
    uint8_t cut;       /* glide to silence within this frame, whatever aim says */
    /* level, pan, reverb, ramp: kept as they are while aim is 0 */
    int32_t level;     /* 0..32767; the mixer squares it */
    int32_t ramp;      /* samples to reach it; 0 counts as one frame */
    uint8_t pan;       /* 0 left, 64 middle, 127 right */
    uint8_t reverb;    /* 0..127 */
    /* true for the whole of this frame, also without start */
    const Pm64Tone* tone;
    float pitch;       /* source samples per output sample */
} Pm64Heard;

typedef struct Pm64Seq Pm64Seq;

/* A song from its first tick; variation 0..3. NULL if the file isn't one or hasn't that variation. files is copied,
 * what it points to stays. The only call that may allocate. */
Pm64Seq* pm64SeqOpen(const Pm64SongFiles* files, int variation);
void pm64SeqClose(Pm64Seq* q);
/* One audio frame on; heard: PM64_SONG_VOICES of them, kept by the caller between calls (zeroed before the first). */
void pm64SeqFrame(Pm64Seq* q, Pm64Heard* heard);
/* The mixer, after a frame: the voice's sample ran out in it. */
void pm64SeqSampleOver(Pm64Seq* q, int voice);
/* 1 once the song's list has come to its end (voices may still sound). */
int pm64SeqOver(const Pm64Seq* q);
/* How many times an endless loop of the song's list has jumped back. */
int pm64SeqLoopsTaken(const Pm64Seq* q);

#ifdef __cplusplus
}
#endif

#endif
