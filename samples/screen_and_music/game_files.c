/*
 * The files of the sample: see game_files.h.
 */
#include "game_files.h"

#include <SDL3/SDL.h>

/* An editor can keep a file locked for some time after it wrote it. */
#define FIRST_PAUSE (50 * SDL_NS_PER_MS)
#define LONGEST_PAUSE (1000 * SDL_NS_PER_MS)

static void* allocate(void* user_data, size_t size, size_t alignment, rkpk_memory_tag tag) {
    (void)user_data;
    (void)tag;
    return SDL_aligned_alloc(alignment, size);
}

static void deallocate(void* user_data, void* memory, size_t size, size_t alignment,
                       rkpk_memory_tag tag) {
    (void)user_data;
    (void)size;
    (void)alignment;
    (void)tag;
    SDL_aligned_free(memory);
}

const char* game_files_result_text(rkpk_result result) {
    switch (result) {
    case RKPK_OK:
        return "ok";
    case RKPK_ERROR_NOT_FOUND:
        return "not found";
    case RKPK_ERROR_FILE_READ:
        return "cannot read the file";
    case RKPK_ERROR_INVALID_PATH:
        return "the path breaks the path rules";
    case RKPK_ERROR_INVALID_PACK:
        return "not a correct pack";
    case RKPK_ERROR_UNSUPPORTED_PACK:
        return "a pack for another version of the library";
    case RKPK_ERROR_CHECKSUM:
        return "the file in the pack is damaged";
    case RKPK_ERROR_OUT_OF_MEMORY:
        return "out of memory";
    default:
        return "error";
    }
}

int game_files_open(game_files* files, const char* pack) {
    SDL_zerop(files);
    rkpk_file_functions functions = {0};
    functions.struct_size = sizeof(functions);
    rkpk_context_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.version = RKPK_VERSION;
    desc.allocator.allocate = allocate;
    desc.allocator.deallocate = deallocate;
    desc.files = &functions;
    /* A released game leaves the watch out, and sets RKPK_SOURCE_NO_LOOSE_FILES below. */
    rkpk_result result = rkpk_desktop_files_get_functions(&functions);
    if (result == RKPK_OK) {
        result = rkpk_desktop_watch_create(&files->watch);
    }
    if (result == RKPK_OK) {
        result = rkpk_desktop_watch_get_lookup(files->watch, &desc.lookup);
    }
    if (result == RKPK_OK) {
        result = rkpk_context_create(&desc, &files->context);
    }
    if (result == RKPK_OK) {
        rkpk_source_desc source = {0};
        source.struct_size = sizeof(source);
        source.kind = RKPK_SOURCE_KIND_PACK;
        source.place = pack;
        source.place_length = SDL_strlen(pack);
        rkpk_source handle = 0;
        result = rkpk_source_add(files->context, &source, &handle);
    }
    if (result != RKPK_OK) {
        SDL_Log("%s: %s", pack, game_files_result_text(result));
    }
    return result == RKPK_OK;
}

/* The watch calls this for each changed file. */
static void add_waiting(void* user_data, const char* path, size_t path_length) {
    game_files* files = user_data;
    waiting_file* file = NULL;
    for (int index = 0; index < files->waiting_count; ++index) {
        waiting_file* other = &files->waiting[index];
        if (other->path_length == path_length && SDL_memcmp(other->path, path, path_length) == 0) {
            file = other;
        }
    }
    if (file == NULL) {
        if (files->waiting_count == GAME_FILES_MAX_WAITING || path_length > sizeof(file->path)) {
            SDL_Log("too many changed files: start the sample again to see %.*s", (int)path_length,
                    path);
            return;
        }
        file = &files->waiting[files->waiting_count];
        ++files->waiting_count;
        SDL_memcpy(file->path, path, path_length);
        file->path_length = path_length;
    }
    file->next_try = 0;
    file->pause = FIRST_PAUSE;
}

/* Tells if the game can read the file now. The user interface and the audio library also
 * give an error for a file that they cannot read. This test keeps such errors out of the
 * log while an editor has the file. */
static int is_readable(const game_files* files, const waiting_file* file) {
    const void* data = NULL;
    size_t size = 0;
    const rkpk_result result =
        rkpk_file_load(files->context, file->path, file->path_length, &data, &size);
    if (result == RKPK_OK) {
        rkpk_file_release(files->context, data, size);
    }
    return result != RKPK_ERROR_FILE_READ;
}

void game_files_update(game_files* files, uint64_t now, game_files_reload reload, void* user_data) {
    rkpk_desktop_watch_poll(files->watch, add_waiting, files);
    int kept = 0;
    for (int index = 0; index < files->waiting_count; ++index) {
        waiting_file* file = &files->waiting[index];
        if (now >= file->next_try) {
            if (is_readable(files, file) && reload(user_data, file->path, file->path_length)) {
                continue;
            }
            /* The watch reports a change one time only, so the sample must try again. */
            file->next_try = now + file->pause;
            file->pause = SDL_min(file->pause * 2, LONGEST_PAUSE);
        }
        if (kept != index) {
            files->waiting[kept] = *file;
        }
        ++kept;
    }
    files->waiting_count = kept;
}

int game_files_close(game_files* files) {
    if (rkpk_context_destroy(files->context) != RKPK_OK) {
        SDL_Log("a file of the pack is still open");
        return 0;
    }
    files->context = NULL;
    /* The context calls the watch at each load, so the watch goes last. */
    rkpk_desktop_watch_destroy(files->watch);
    files->watch = NULL;
    return 1;
}
