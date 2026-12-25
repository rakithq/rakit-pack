/*
 * The files of the sample: one pack, and the loose files in its folder. A watch
 * finds the loose files that change while the sample runs.
 */
#ifndef GAME_FILES_H
#define GAME_FILES_H

#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <stddef.h>
#include <stdint.h>

/* The most changed files that can wait at one time. The sample has fewer files. */
#define GAME_FILES_MAX_WAITING 32

/* A changed file that the game did not load again yet. */
typedef struct waiting_file {
    /* As the game gave it to the load. It can have a "/" in front. */
    char path[RKPK_MAX_PATH_LENGTH + 1];
    size_t path_length;
    /* The time of the next try, and the time between two tries, in nanoseconds. */
    uint64_t next_try;
    uint64_t pause;
} waiting_file;

typedef struct game_files {
    rkpk_context* context;
    rkpk_desktop_watch* watch;
    waiting_file waiting[GAME_FILES_MAX_WAITING];
    int waiting_count;
} game_files;

/* Loads the changed file at `path` again. Gives 0 when it cannot read the file now:
 * then game_files_update tries again later. */
typedef int (*game_files_reload)(void* user_data, const char* path, size_t path_length);

/* Opens the pack at the place `pack`. Gives 0 on failure: then call game_files_close
 * too. */
int game_files_open(game_files* files, const char* pack);

/* Finds the changed files, and calls `reload` for each one. Call it one time in each
 * frame. `now` is the time in nanoseconds, from any start. */
void game_files_update(game_files* files, uint64_t now, game_files_reload reload, void* user_data);

/* Closes the pack. Gives 0 when a file is still open, and then closes nothing. */
int game_files_close(game_files* files);

/* Gives a text for a result, for the log. */
const char* game_files_result_text(rkpk_result result);

#endif
