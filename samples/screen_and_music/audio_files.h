/*
 * Connects Rakit Audio to Rakit Pack. Event files and short sounds load at once. Music
 * comes in parts: a loading thread reads them, so that a slow disk does not stop the
 * game thread.
 */
#ifndef AUDIO_FILES_H
#define AUDIO_FILES_H

#include "rakit_audio.h"
#include "rakit_pack.h"

#include <SDL3/SDL.h>
#include <stddef.h>
#include <stdint.h>

/* The most reads that can wait at one time. Rakit Audio asks again later for a read that
 * has no place. */
#define AUDIO_FILES_MAX_READS 64

/* One part of a file that Rakit Audio asked for. */
typedef struct audio_read {
    rkpk_file file;
    uint64_t position;
    void* buffer;
    size_t size;
    rkau_stream_request* request;
} audio_read;

typedef struct audio_files {
    rkpk_context* context;
    SDL_Thread* thread;
    /* The lock protects the reads that wait and `is_stopping`. */
    SDL_Mutex* lock;
    SDL_Condition* wake;
    audio_read reads[AUDIO_FILES_MAX_READS];
    int first_read;
    int read_count;
    int is_stopping;
    /* The parts that the loading thread read, for the screen. */
    SDL_AtomicInt parts;
} audio_files;

/* Starts the loading thread. Gives 0 on failure: then call audio_files_stop too. */
int audio_files_start(audio_files* files, rkpk_context* context);

/* Gives the interfaces for rkau_context_desc.files and rkau_context_desc.streams. */
rkau_file_interface audio_files_get_interface(audio_files* files);
rkau_stream_interface audio_files_get_streams(audio_files* files);

/* Completes all reads and stops the loading thread. Call it after the last
 * rkau_context_update and before rkau_context_destroy, which closes the files. `files`
 * must stay valid until then. */
void audio_files_stop(audio_files* files);

#endif
