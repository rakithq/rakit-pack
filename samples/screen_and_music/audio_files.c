/*
 * Connects Rakit Audio to Rakit Pack: see audio_files.h.
 */
#include "audio_files.h"

static rkau_result to_audio_result(rkpk_result result) {
    switch (result) {
    case RKPK_OK:
        return RKAU_OK;
    case RKPK_ERROR_OUT_OF_MEMORY:
        return RKAU_ERROR_OUT_OF_MEMORY;
    case RKPK_ERROR_NOT_FOUND:
        return RKAU_ERROR_NOT_FOUND;
    default:
        return RKAU_ERROR_FILE_READ;
    }
}

/* ---- Full files ---- */

static rkau_result load(void* user_data, const char* path, size_t path_length,
                        const void** out_data, size_t* out_size) {
    const audio_files* files = user_data;
    return to_audio_result(rkpk_file_load(files->context, path, path_length, out_data, out_size));
}

static void release(void* user_data, const void* data, size_t size) {
    const audio_files* files = user_data;
    rkpk_file_release(files->context, data, size);
}

/* ---- Parts of files ---- */

/* Rakit Audio calls open_stream, read_stream and close_stream on the game thread. An open
 * is fast: the pack is open already, and its file list is in memory. */
static rkau_result open_stream(void* user_data, const char* path, size_t path_length,
                               void** out_stream, uint64_t* out_size) {
    const audio_files* files = user_data;
    rkpk_file* file = SDL_malloc(sizeof(*file));
    if (file == NULL) {
        return RKAU_ERROR_OUT_OF_MEMORY;
    }
    const rkpk_result opened = rkpk_file_open(files->context, path, path_length, file);
    if (opened != RKPK_OK) {
        SDL_free(file);
        return to_audio_result(opened);
    }
    const rkpk_result measured = rkpk_file_get_size(files->context, *file, out_size);
    if (measured != RKPK_OK) {
        rkpk_file_close(files->context, *file);
        SDL_free(file);
        return to_audio_result(measured);
    }
    *out_stream = file;
    return RKAU_OK;
}

static void close_stream(void* user_data, void* stream) {
    const audio_files* files = user_data;
    rkpk_file* file = stream;
    rkpk_file_close(files->context, *file);
    SDL_free(file);
}

/* Gives the read to the loading thread, and does not wait for it. */
static rkau_result read_stream(void* user_data, void* stream, uint64_t offset, void* buffer,
                               size_t size, rkau_stream_request* request) {
    audio_files* files = user_data;
    const audio_read read = {*(const rkpk_file*)stream, offset, buffer, size, request};
    rkau_result result = RKAU_ERROR_FILE_READ;
    SDL_LockMutex(files->lock);
    if (files->read_count < AUDIO_FILES_MAX_READS) {
        files->reads[(files->first_read + files->read_count) % AUDIO_FILES_MAX_READS] = read;
        ++files->read_count;
        SDL_SignalCondition(files->wake);
        result = RKAU_OK;
    }
    SDL_UnlockMutex(files->lock);
    return result;
}

/* Waits for the next read. Gives 0 when the thread must stop and no read waits. */
static int take_read(audio_files* files, audio_read* out_read) {
    SDL_LockMutex(files->lock);
    while (files->read_count == 0 && !files->is_stopping) {
        SDL_WaitCondition(files->wake, files->lock);
    }
    const int has_read = files->read_count > 0;
    if (has_read) {
        *out_read = files->reads[files->first_read];
        files->first_read = (files->first_read + 1) % AUDIO_FILES_MAX_READS;
        --files->read_count;
    }
    SDL_UnlockMutex(files->lock);
    return has_read;
}

/* The loading thread. The lock is free during the read from the disk. */
static int SDLCALL run_loading_thread(void* user_data) {
    audio_files* files = user_data;
    audio_read read;
    while (take_read(files, &read)) {
        size_t size = 0;
        const rkpk_result result =
            rkpk_file_read(files->context, read.file, read.position, read.buffer, read.size, &size);
        SDL_AddAtomicInt(&files->parts, 1);
        /* From here on, Rakit Audio can use the buffer, and also close the file. */
        rkau_stream_read_complete(read.request, to_audio_result(result), size);
    }
    return 0;
}

int audio_files_start(audio_files* files, rkpk_context* context) {
    SDL_zerop(files);
    files->context = context;
    files->lock = SDL_CreateMutex();
    files->wake = SDL_CreateCondition();
    if (files->lock != NULL && files->wake != NULL) {
        files->thread = SDL_CreateThread(run_loading_thread, "loading", files);
    }
    if (files->thread == NULL) {
        SDL_Log("cannot start the loading thread: %s", SDL_GetError());
        return 0;
    }
    return 1;
}

rkau_file_interface audio_files_get_interface(audio_files* files) {
    const rkau_file_interface interface_ = {files, load, release};
    return interface_;
}

rkau_stream_interface audio_files_get_streams(audio_files* files) {
    const rkau_stream_interface streams = {files, open_stream, read_stream, close_stream};
    return streams;
}

void audio_files_stop(audio_files* files) {
    if (files->thread != NULL) {
        SDL_LockMutex(files->lock);
        files->is_stopping = 1;
        SDL_SignalCondition(files->wake);
        SDL_UnlockMutex(files->lock);
        SDL_WaitThread(files->thread, NULL);
        files->thread = NULL;
    }
    SDL_DestroyCondition(files->wake);
    SDL_DestroyMutex(files->lock);
    files->wake = NULL;
    files->lock = NULL;
}
