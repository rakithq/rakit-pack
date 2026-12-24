/*
 * Connects Rakit UI to Rakit Pack: see ui_files.h.
 */
#include "ui_files.h"

#include <stddef.h>

static rkui_result load(void* user_data, const char* path, size_t path_length,
                        const void** out_data, size_t* out_size) {
    switch (rkpk_file_load(user_data, path, path_length, out_data, out_size)) {
    case RKPK_OK:
        return RKUI_OK;
    case RKPK_ERROR_OUT_OF_MEMORY:
        return RKUI_ERROR_OUT_OF_MEMORY;
    default:
        return RKUI_ERROR_FILE_READ;
    }
}

static void release(void* user_data, const void* data, size_t size) {
    rkpk_file_release(user_data, data, size);
}

rkui_file_interface ui_files_get_interface(rkpk_context* context) {
    const rkui_file_interface files = {context, load, release};
    return files;
}
