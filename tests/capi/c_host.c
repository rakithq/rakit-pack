/* A minimal host written in C. The headers must be valid C11, and a C program
 * must be able to link and call each function. */
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <stdio.h>

#define CHECK(condition)                                                                           \
    do {                                                                                           \
        if (!(condition)) {                                                                        \
            fprintf(stderr, "line %d: %s is false\n", __LINE__, #condition);                       \
            return 1;                                                                              \
        }                                                                                          \
    } while (0)

/* The allocator has two blocks, which the context and its table of open files
 * take. */
static _Alignas(16) unsigned char memory[2][1024];

static void* allocate(void* user_data, size_t size, size_t alignment, rkpk_memory_tag tag) {
    int* live = user_data;
    (void)tag;
    if (*live == 2 || size > sizeof(memory[0]) || alignment > 16) {
        return NULL;
    }
    return memory[(*live)++];
}

static rkpk_list_action count_file(void* user_data, const char* path, size_t path_length) {
    int* count = user_data;
    (void)path;
    (void)path_length;
    ++*count;
    return RKPK_LIST_CONTINUE;
}

static void deallocate(void* user_data, void* block, size_t size, size_t alignment,
                       rkpk_memory_tag tag) {
    int* live = user_data;
    (void)block;
    (void)size;
    (void)alignment;
    (void)tag;
    --*live;
}

int main(void) {
    CHECK(rkpk_get_version() == RKPK_VERSION);
    (void)rkpk_get_build_options();

    rkpk_file_functions files = {0};
    files.struct_size = sizeof(files);
    CHECK(rkpk_desktop_files_get_functions(&files) == RKPK_OK);

    int live = 0;
    rkpk_context_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.version = RKPK_VERSION;
    desc.allocator.user_data = &live;
    desc.allocator.allocate = allocate;
    desc.allocator.deallocate = deallocate;
    desc.files = &files;
    desc.max_open_files = 4;
    rkpk_context* context = NULL;
    CHECK(rkpk_context_create(&desc, &context) == RKPK_OK);

    /* The blocks are in use, so there is no memory for the source. */
    rkpk_source_desc folder = {0};
    folder.struct_size = sizeof(folder);
    folder.kind = RKPK_SOURCE_KIND_FOLDER;
    folder.place = "data";
    folder.place_length = 4;
    rkpk_source source = 0;
    CHECK(rkpk_source_add(context, &folder, &source) == RKPK_ERROR_OUT_OF_MEMORY);
    CHECK(rkpk_source_remove(context, source) == RKPK_ERROR_INVALID_HANDLE);

    const void* data = NULL;
    size_t size = 0;
    CHECK(rkpk_file_load(context, "a.txt", 5, &data, &size) == RKPK_ERROR_NOT_FOUND);
    CHECK(rkpk_file_release(context, data, size) == RKPK_OK);

    rkpk_file file = 0;
    uint64_t file_size = 0;
    unsigned char bytes[4];
    CHECK(rkpk_file_open(context, "a.txt", 5, &file) == RKPK_ERROR_NOT_FOUND);
    CHECK(rkpk_file_get_size(context, file, &file_size) == RKPK_ERROR_INVALID_HANDLE);
    CHECK(rkpk_file_read(context, file, 0, bytes, sizeof(bytes), &size) ==
          RKPK_ERROR_INVALID_HANDLE);
    CHECK(rkpk_file_close(context, file) == RKPK_ERROR_INVALID_HANDLE);
    int count = 0;
    CHECK(rkpk_file_list(context, "/", 1, count_file, &count) == RKPK_OK);
    CHECK(count == 0);
    CHECK(rkpk_context_destroy(context) == RKPK_OK);
    CHECK(live == 0);
    return 0;
}
