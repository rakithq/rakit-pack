/*
 * Rakit Pack: public C API.
 *
 * This header is the stable contract of the library. It follows the rules in
 * docs/c-api-rules.md. It must compile as C11 and as C++.
 */
#ifndef RAKIT_PACK_H
#define RAKIT_PACK_H

#include <stddef.h>
#include <stdint.h>

#if defined(RKPK_SHARED)
#if defined(_WIN32)
#if defined(RKPK_BUILD)
#define RKPK_API __declspec(dllexport)
#else
#define RKPK_API __declspec(dllimport)
#endif
#else
#define RKPK_API __attribute__((visibility("default")))
#endif
#else
#define RKPK_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------------
 * Version
 * ------------------------------------------------------------------------ */

/** @brief The major version of this header. */
#define RKPK_VERSION_MAJOR 0
/** @brief The minor version of this header. */
#define RKPK_VERSION_MINOR 1
/** @brief The patch version of this header. */
#define RKPK_VERSION_PATCH 0

/** @brief Casts a value to uint32_t, with a C++ cast in C++ and a C cast in C. */
#ifdef __cplusplus
#define RKPK_U32(value) static_cast<uint32_t>(value)
#else
#define RKPK_U32(value) ((uint32_t)(value))
#endif

/**
 * @brief Packs a version into 32 bits: 10 bits major, 10 bits minor, 12 bits
 * patch.
 */
#define RKPK_MAKE_VERSION(major, minor, patch)                                                     \
    ((RKPK_U32(major) << 22u) | (RKPK_U32(minor) << 12u) | RKPK_U32(patch))
/** @brief Gives the major version from a packed version. */
#define RKPK_VERSION_GET_MAJOR(version) (RKPK_U32(version) >> 22u)
/** @brief Gives the minor version from a packed version. */
#define RKPK_VERSION_GET_MINOR(version) ((RKPK_U32(version) >> 12u) & 0x3FFu)
/** @brief Gives the patch version from a packed version. */
#define RKPK_VERSION_GET_PATCH(version) (RKPK_U32(version) & 0xFFFu)

/** @brief The packed version of this header. */
#define RKPK_VERSION RKPK_MAKE_VERSION(RKPK_VERSION_MAJOR, RKPK_VERSION_MINOR, RKPK_VERSION_PATCH)

/**
 * @brief Gives the version of the compiled library.
 *
 * It does not return a result code, because it cannot fail
 * (docs/c-api-rules.md, rule 5.5). A host can compare the result with
 * RKPK_VERSION.
 *
 * @return The version of the library, packed with RKPK_MAKE_VERSION.
 */
RKPK_API uint32_t rkpk_get_version(void);

/* ------------------------------------------------------------------------
 * Build options
 * ------------------------------------------------------------------------ */

/**
 * @brief Gives the build options of the compiled library.
 *
 * Build options are choices that change the compiled library, for example a
 * decoder that a build can leave out. They never change this header or the
 * ABI (docs/c-api-rules.md, section 10). A host or a language binding can use
 * this function to check what a prebuilt library can do.
 *
 * Rakit Pack has no build options, so the result is always 0.
 *
 * @return A set of RKPK_BUILD_OPTION_* bits.
 */
RKPK_API uint32_t rkpk_get_build_options(void);

/* ------------------------------------------------------------------------
 * Results
 * ------------------------------------------------------------------------ */

/** @brief The result of a function that can fail. RKPK_OK is zero. */
typedef int32_t rkpk_result;
enum {
    /** @brief The function did its work. */
    RKPK_OK = 0,
    /** @brief An argument is null or has a value that the function cannot use. */
    RKPK_ERROR_INVALID_ARGUMENT = 1,
    /**
     * @brief The struct_size field of a struct is outside the range that the
     * library knows.
     */
    RKPK_ERROR_INVALID_STRUCT_SIZE = 2,
    /** @brief The version in a description cannot work with this library. */
    RKPK_ERROR_VERSION_MISMATCH = 3,
    /**
     * @brief The host allocator returned null, or the file functions had no
     * memory.
     */
    RKPK_ERROR_OUT_OF_MEMORY = 4,
    /** @brief A path breaks the path rules (see rkpk_file_load). */
    RKPK_ERROR_INVALID_PATH = 5,
    /**
     * @brief No source has a file at the path, or there is no pack at the place
     * of a new source.
     */
    RKPK_ERROR_NOT_FOUND = 6,
    /**
     * @brief A file is there, but the file functions cannot open or read it,
     * for example because the program has no permission.
     */
    RKPK_ERROR_FILE_READ = 7,
    /**
     * @brief A handle names nothing, for example a source that the host
     * removed. The function changes nothing.
     */
    RKPK_ERROR_INVALID_HANDLE = 8,
    /**
     * @brief A file is not a pack, or its header or its file list is damaged.
     */
    RKPK_ERROR_INVALID_PACK = 9,
    /**
     * @brief A pack has a format version or a compression that this library
     * does not know, for example because the library is older than the pack.
     */
    RKPK_ERROR_UNSUPPORTED_PACK = 10,
    /** @brief The bytes of a file in a pack are damaged. */
    RKPK_ERROR_CHECKSUM = 11
};

/* ------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------ */

/** @brief Tells the host what an allocation is for. */
typedef uint32_t rkpk_memory_tag;
enum {
    /** @brief The context object. */
    RKPK_MEMORY_TAG_CONTEXT = 0,
    /**
     * @brief The source list, with the places of the sources and the file lists
     * of the packs.
     */
    RKPK_MEMORY_TAG_SOURCE = 1,
    /**
     * @brief The bytes of a loaded file. The host gives them back with
     * rkpk_file_release.
     */
    RKPK_MEMORY_TAG_FILE = 2
};

/**
 * @brief The host allocator. The library gets all of its memory from it.
 *
 * This struct is frozen: it never changes, so it has no struct_size.
 */
typedef struct rkpk_allocator {
    /** @brief A value that the library gives back to each callback. */
    void* user_data;
    /**
     * @brief Gives a block of at least `size` bytes, aligned to `alignment`
     * (a power of two), or null when there is no memory. A block without that
     * alignment gives RKPK_ERROR_INVALID_ARGUMENT from the call that needed
     * it.
     */
    void* (*allocate)(void* user_data, size_t size, size_t alignment, rkpk_memory_tag tag);
    /**
     * @brief Releases a block from `allocate`. The library gives the same
     * size, alignment and tag as for `allocate`.
     */
    void (*deallocate)(void* user_data, void* memory, size_t size, size_t alignment,
                       rkpk_memory_tag tag);
} rkpk_allocator;

/* ------------------------------------------------------------------------
 * Host file functions
 * ------------------------------------------------------------------------ */

/**
 * @brief The host file functions. The library opens and reads all files
 * through them, so that it works on each platform. rakit_pack_desktop.h has
 * ready-made functions for the desktop.
 *
 * A place tells these functions where a file is, for example
 * `game/data/a.txt` or `game/base.rkpk`. For a file in a folder source, it is
 * the place of the source, a `/` and the path of the file in the folder. The
 * library puts no `/` there when the place of the source ends with `/` or `\`.
 * For a loose file of a pack, the library uses the folder that contains the
 * pack in the same way (see rkpk_source_add).
 *
 * The library calls these functions only during a call of the host, on the
 * thread of that call. They must not call functions of the same context.
 */
typedef struct rkpk_file_functions {
    /** @brief The size of this struct in the host: sizeof(rkpk_file_functions). */
    uint32_t struct_size;
    /** @brief A value that the library gives back to each callback. */
    void* user_data;
    /**
     * @brief Opens the file at `place` (UTF-8, `place_length` bytes, with no
     * terminating zero) for reads. Gives a value of the host for the open
     * file, which can be null, and the size of the file in bytes.
     *
     * Returns RKPK_OK, or:
     * - RKPK_ERROR_NOT_FOUND when there is no file at the place, also when a
     *   folder is there or when the system cannot have a file with this name.
     *   The search then goes on. Most files of a game in packs have no loose
     *   file, so this is a frequent result.
     * - RKPK_ERROR_OUT_OF_MEMORY when the host has no memory.
     * - RKPK_ERROR_FILE_READ when a file is there but does not open. Each
     *   other value counts as this one.
     *
     * The library calls `close` only for a file that did open.
     */
    rkpk_result (*open)(void* user_data, const char* place, size_t place_length, void** out_file,
                        uint64_t* out_size);
    /**
     * @brief Reads `size` bytes at `position` of an open file into `buffer`,
     * and gives the number of bytes. The number is smaller than `size` only
     * at the end of the file.
     *
     * More than one thread can read from the same open file at the same time,
     * so a file has no shared read position.
     *
     * Returns RKPK_OK, or the values of `open` for a failure.
     * RKPK_ERROR_NOT_FOUND counts as RKPK_ERROR_FILE_READ here.
     */
    rkpk_result (*read)(void* user_data, void* file, uint64_t position, void* buffer, size_t size,
                        size_t* out_size);
    /** @brief Closes a file from `open`. */
    void (*close)(void* user_data, void* file);
} rkpk_file_functions;

/* ------------------------------------------------------------------------
 * Context
 * ------------------------------------------------------------------------ */

/**
 * @brief A source list with its settings. The library has no other state, so
 * a host can make more than one context.
 *
 * One thread uses a context at a time.
 */
typedef struct rkpk_context rkpk_context;

/** @brief The settings of a new context. Set all bytes to zero first. */
typedef struct rkpk_context_desc {
    /** @brief The size of this struct in the host: sizeof(rkpk_context_desc). */
    uint32_t struct_size;
    /** @brief The version of the header in the host: RKPK_VERSION. */
    uint32_t version;
    /** @brief The host allocator. Both functions are necessary. */
    rkpk_allocator allocator;
    /**
     * @brief The host file functions. All functions are necessary. The
     * library copies the struct.
     */
    const rkpk_file_functions* files;
} rkpk_context_desc;

/**
 * @brief Makes a context with no sources.
 *
 * @param desc The settings.
 * @param out_context Gets the new context on success, and null on failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT,
 * RKPK_ERROR_INVALID_STRUCT_SIZE (also for desc->files),
 * RKPK_ERROR_VERSION_MISMATCH or RKPK_ERROR_OUT_OF_MEMORY.
 */
RKPK_API rkpk_result rkpk_context_create(const rkpk_context_desc* desc, rkpk_context** out_context);

/**
 * @brief Destroys a context with its source list.
 *
 * Release all loaded files first: the context has the allocator that takes
 * their memory back.
 *
 * @param context The context, or null. A null context does nothing.
 * @return RKPK_OK.
 */
RKPK_API rkpk_result rkpk_context_destroy(rkpk_context* context);

/* ------------------------------------------------------------------------
 * Sources
 * ------------------------------------------------------------------------ */

/** @brief The largest length of a place in a description, in bytes. */
#define RKPK_MAX_PLACE_LENGTH 4096

/**
 * @brief Names one source of a context. 0 is never a handle. A context never
 * uses a handle again, so the handle of a source that the host removed gives
 * RKPK_ERROR_INVALID_HANDLE.
 */
typedef uint64_t rkpk_source;

/** @brief What a source is. */
typedef uint32_t rkpk_source_kind;
enum {
    /** @brief A folder with files. */
    RKPK_SOURCE_KIND_FOLDER = 1,
    /** @brief A pack: one file that holds many files (docs/pack-format.md). */
    RKPK_SOURCE_KIND_PACK = 2
};

/** @brief A set of RKPK_SOURCE_* bits that change how a source works. */
typedef uint32_t rkpk_source_flags;
enum {
    /**
     * @brief A load from the pack does not compare the checksum of the file.
     * This saves time when the host trusts the disk, but a damaged file then
     * gives damaged bytes and RKPK_OK. rkpk_source_add still checks the header
     * and the file list. The flag changes nothing for a folder, because loose
     * files have no checksum.
     */
    RKPK_SOURCE_NO_CHECKSUM = 1,
    /**
     * @brief A loose file in the folder of the pack does not replace a file in
     * it, so the source has only the files of the pack. Set the flag for a
     * released game. The flag changes nothing for a folder.
     */
    RKPK_SOURCE_NO_LOOSE_FILES = 2
};

/** @brief The description of a source. Set all bytes to zero first. */
typedef struct rkpk_source_desc {
    /** @brief The size of this struct in the host: sizeof(rkpk_source_desc). */
    uint32_t struct_size;
    /** @brief RKPK_SOURCE_KIND_FOLDER or RKPK_SOURCE_KIND_PACK. */
    rkpk_source_kind kind;
    /**
     * @brief The place of the source, for the host file functions, for example
     * `game/data` or `game/base.rkpk`. It has 1 to RKPK_MAX_PLACE_LENGTH bytes,
     * with no terminating zero. The path rules do not apply to it. The library
     * copies the text.
     */
    const char* place;
    /** @brief The length of `place` in bytes. */
    size_t place_length;
    /** @brief RKPK_SOURCE_* bits, or 0. An unknown bit is an error. */
    rkpk_source_flags flags;
    /**
     * @brief The start path: all files of the source get it in front of their
     * own path. With `player`, the file `a.txt` of the source has the path
     * `player/a.txt`, and the source has no file at another path.
     *
     * The path rules of rkpk_file_load apply to it, but it can also have a `/`
     * at its end, and it can be empty: `player`, `player/` and `/player/` are
     * the same. Null with the length 0, an empty text and `/` mean no start
     * path. Uppercase and lowercase letters are always different in it, also
     * for a folder on Windows. The library copies the text.
     */
    const char* start_path;
    /** @brief The length of `start_path` in bytes. */
    size_t start_path_length;
} rkpk_source_desc;

/**
 * @brief Adds a source at the end of the source list. The last source that
 * has a file wins. Thus a patch is one more pack at the end of the list.
 *
 * The function does not check that a folder exists: a folder that is not
 * there has no files.
 *
 * The function opens a pack, reads its header and its file list, and checks
 * them. The pack stays open until rkpk_source_remove or rkpk_context_destroy.
 * The checks find damage, but not a change that a person made on purpose. They
 * do not read the files in the pack: rkpk_file_load checks the file that it
 * loads.
 *
 * A loose file in the folder of the pack wins over the pack, also when the
 * pack does not have the file. For the pack `game/base.rkpk`, the loose file of
 * the path `a.txt` is `game/a.txt`. RKPK_SOURCE_NO_LOOSE_FILES turns this off.
 * The folder of the pack is the part of its place before the last `/` or `\`.
 * A pack with neither is in the working folder. When more than one pack has the
 * same folder, byte for byte, and the same start path, a search tries the loose
 * file one time, for the last of these packs.
 *
 * @param context The context.
 * @param desc The description of the source.
 * @param out_source Gets the handle of the new source on success, and 0 on
 * failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT (also for a place with a
 * wrong length and for an unknown flag), RKPK_ERROR_INVALID_STRUCT_SIZE,
 * RKPK_ERROR_INVALID_PATH for a bad start path, or RKPK_ERROR_OUT_OF_MEMORY.
 * For a pack also RKPK_ERROR_NOT_FOUND when there is no file at the place,
 * RKPK_ERROR_FILE_READ, RKPK_ERROR_INVALID_PACK or
 * RKPK_ERROR_UNSUPPORTED_PACK.
 */
RKPK_API rkpk_result rkpk_source_add(rkpk_context* context, const rkpk_source_desc* desc,
                                     rkpk_source* out_source);

/**
 * @brief Removes a source from the source list, and closes its pack. The bytes
 * of files that the host loaded from it stay valid.
 *
 * @param context The context.
 * @param source The handle of the source.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT or
 * RKPK_ERROR_INVALID_HANDLE.
 */
RKPK_API rkpk_result rkpk_source_remove(rkpk_context* context, rkpk_source source);

/* ------------------------------------------------------------------------
 * Files
 * ------------------------------------------------------------------------ */

/** @brief The largest length of a path, in bytes, without a `/` at its start. */
#define RKPK_MAX_PATH_LENGTH 1024

/** @brief The alignment of the bytes of a loaded file. */
#define RKPK_FILE_ALIGNMENT 64

/**
 * @brief Loads all bytes of a file from the last source that has it.
 *
 * Only a file that is not there lets the search go on to the next source. A
 * file that is there but cannot be read stops it, and gives its error.
 *
 * The path rules: a path is UTF-8 and has `/` between its parts, for example
 * `sound/step.wav`. A `/` at the start changes nothing. After it, the path has
 * 1 to RKPK_MAX_PATH_LENGTH bytes. An empty part, `.`, `..`, `\`, `:`, a zero
 * byte and text that is not valid UTF-8 give RKPK_ERROR_INVALID_PATH. Thus a
 * path cannot name a file outside its source, but a link in a folder can go
 * there. Uppercase and lowercase letters are different, but in a folder the
 * file functions decide: Windows finds a file with other letters too.
 *
 * The bytes come from the host allocator in one allocation, aligned to
 * RKPK_FILE_ALIGNMENT. The host gives them back with rkpk_file_release. The
 * search for the file makes no allocation, but it uses about 5 KiB of the
 * stack.
 *
 * @param context The context.
 * @param path The path (UTF-8, `path_length` bytes, with no terminating
 * zero).
 * @param path_length The length of `path` in bytes.
 * @param out_data Gets the bytes on success. Gets null for an empty file and
 * on failure.
 * @param out_size Gets the number of bytes on success, and 0 on failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT, RKPK_ERROR_INVALID_PATH,
 * RKPK_ERROR_NOT_FOUND, RKPK_ERROR_FILE_READ (also when the file became
 * smaller during the load), RKPK_ERROR_OUT_OF_MEMORY or, for a file in a pack
 * whose bytes do not have the checksum of the file list, RKPK_ERROR_CHECKSUM.
 */
RKPK_API rkpk_result rkpk_file_load(rkpk_context* context, const char* path, size_t path_length,
                                    const void** out_data, size_t* out_size);

/**
 * @brief Gives the memory of a loaded file back to the host allocator.
 *
 * @param context The context that loaded the file.
 * @param data The bytes from rkpk_file_load, or null. Null does nothing.
 * @param size The size from the same rkpk_file_load.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT.
 */
RKPK_API rkpk_result rkpk_file_release(rkpk_context* context, const void* data, size_t size);

#ifdef __cplusplus
}
#endif

#endif /* RAKIT_PACK_H */
