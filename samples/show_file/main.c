/*
 * Loads files from a folder by their paths, and shows them.
 *
 *     show_file FOLDER PATH...
 *
 * For example: show_file samples/show_file/data text/hello.txt
 *
 * The folder is a source of a Rakit Pack context, so the program shows the
 * smallest host: an allocator, the file functions for the desktop, one source,
 * and a load with its release. It exits with 0 when all files loaded, with 1
 * when one did not, and with 2 for a wrong command line.
 */
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The host allocator, on the C heap. malloc does not take an alignment, so the
 * start of the heap block is in front of the aligned block. */
static void* allocate(void* user_data, size_t size, size_t alignment, rkpk_memory_tag tag) {
    (void)user_data;
    (void)tag;
    if (size > SIZE_MAX - alignment - sizeof(void*)) {
        return NULL;
    }
    unsigned char* base = malloc(size + alignment + sizeof(void*));
    if (base == NULL) {
        return NULL;
    }
    const uintptr_t first = (uintptr_t)(base + sizeof(void*));
    const size_t step = (alignment - (first % alignment)) % alignment;
    unsigned char* memory = base + sizeof(void*) + step;
    memcpy(memory - sizeof(void*), &base, sizeof(void*));
    return memory;
}

static void deallocate(void* user_data, void* memory, size_t size, size_t alignment,
                       rkpk_memory_tag tag) {
    (void)user_data;
    (void)size;
    (void)alignment;
    (void)tag;
    void* base = NULL;
    memcpy(&base, (unsigned char*)memory - sizeof(void*), sizeof(void*));
    free(base);
}

static const char* result_text(rkpk_result result) {
    switch (result) {
    case RKPK_OK:
        return "ok";
    case RKPK_ERROR_INVALID_PATH:
        return "the path breaks the path rules";
    case RKPK_ERROR_NOT_FOUND:
        return "not found";
    case RKPK_ERROR_FILE_READ:
        return "cannot read the file";
    case RKPK_ERROR_OUT_OF_MEMORY:
        return "out of memory";
    default:
        return "error";
    }
}

/* Loads the file at `path` and shows it. Returns 0 when it did not load. */
static int show_file(rkpk_context* context, const char* path) {
    const void* data = NULL;
    size_t size = 0;
    const rkpk_result result = rkpk_file_load(context, path, strlen(path), &data, &size);
    if (result != RKPK_OK) {
        printf("%s: %s (result %d)\n", path, result_text(result), (int)result);
        return 0;
    }
    printf("%s: %llu bytes\n", path, (unsigned long long)size);
    /* An empty file has no bytes, and its data is null. */
    if (size > 0) {
        fwrite(data, 1, size, stdout);
        if (((const char*)data)[size - 1] != '\n') {
            printf("\n");
        }
    }
    rkpk_file_release(context, data, size);
    return 1;
}

int main(int argc, char** argv) {
    if (argc < 3) {
        fprintf(stderr, "usage: show_file FOLDER PATH...\n");
        return 2;
    }

    rkpk_file_functions files = {0};
    files.struct_size = sizeof(files);
    rkpk_desktop_files_get_functions(&files);

    rkpk_context_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.version = RKPK_VERSION;
    desc.allocator.allocate = allocate;
    desc.allocator.deallocate = deallocate;
    desc.files = &files;
    rkpk_context* context = NULL;
    rkpk_result result = rkpk_context_create(&desc, &context);
    if (result != RKPK_OK) {
        fprintf(stderr, "cannot make the context: %s\n", result_text(result));
        return 1;
    }

    rkpk_source_desc folder = {0};
    folder.struct_size = sizeof(folder);
    folder.kind = RKPK_SOURCE_KIND_FOLDER;
    folder.place = argv[1];
    folder.place_length = strlen(argv[1]);
    rkpk_source source = 0;
    result = rkpk_source_add(context, &folder, &source);
    if (result != RKPK_OK) {
        fprintf(stderr, "cannot add the folder '%s': %s\n", argv[1], result_text(result));
        rkpk_context_destroy(context);
        return 1;
    }

    int loaded = 1;
    for (int index = 2; index < argc; ++index) {
        loaded = show_file(context, argv[index]) && loaded;
    }
    rkpk_context_destroy(context);
    return loaded ? 0 : 1;
}
