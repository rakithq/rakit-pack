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
    RKPK_ERROR_CHECKSUM = 11,
    /**
     * @brief The context has as many open files as rkpk_context_desc allows.
     * Close one, or make the context with a larger maximum.
     */
    RKPK_ERROR_TOO_MANY_OPEN_FILES = 12,
    /**
     * @brief A file of the source or of the context is open, so the host cannot
     * remove the source or destroy the context now. The function changes
     * nothing.
     */
    RKPK_ERROR_BUSY = 13
};

/* ------------------------------------------------------------------------
 * Memory
 * ------------------------------------------------------------------------ */

/** @brief Tells the host what an allocation is for. */
typedef uint32_t rkpk_memory_tag;
enum {
    /** @brief The context object and its table of open files. */
    RKPK_MEMORY_TAG_CONTEXT = 0,
    /**
     * @brief The source list, with the places of the sources and the file lists
     * of the packs.
     */
    RKPK_MEMORY_TAG_SOURCE = 1,
    /**
     * @brief The bytes of a loaded file. The host gives them back with
     * rkpk_file_release. An open file has no memory of its own.
     */
    RKPK_MEMORY_TAG_FILE = 2,
    /**
     * @brief The paths that a running rkpk_file_list collects. The library
     * gives them back before the function returns.
     */
    RKPK_MEMORY_TAG_LIST = 3
};

/**
 * @brief The host allocator. The library gets all of its memory from it.
 *
 * When more than one thread uses a context, both functions must work from many
 * threads at the same time.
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
 * Lists
 * ------------------------------------------------------------------------ */

/** @brief What a list does after a call of its callback. */
typedef uint32_t rkpk_list_action;
enum {
    /** @brief The list goes on with the next file. */
    RKPK_LIST_CONTINUE = 0,
    /** @brief The list stops. Each other value counts as this one. */
    RKPK_LIST_STOP = 1
};

/**
 * @brief Gets one file of a list. The game gives such a function to
 * rkpk_file_list, and the library gives one to the `list` function of the host.
 *
 * @param user_data The value that came with the callback.
 * @param path The path of the file (UTF-8, `path_length` bytes, with no
 * terminating zero). It is valid only during the call.
 * @param path_length The length of `path` in bytes.
 * @return RKPK_LIST_CONTINUE for the next file, or RKPK_LIST_STOP for no more
 * calls.
 */
typedef rkpk_list_action (*rkpk_list_callback)(void* user_data, const char* path,
                                               size_t path_length);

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
 * thread of that call. They must not call functions of the same context. When
 * more than one thread uses a context, all four functions must work from many
 * threads at the same time, also for the same open file.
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
     * so a file has no shared read position. A pack is one such file: the
     * library opens it one time, and all threads read from it.
     *
     * Returns RKPK_OK, or the values of `open` for a failure.
     * RKPK_ERROR_NOT_FOUND counts as RKPK_ERROR_FILE_READ here.
     */
    rkpk_result (*read)(void* user_data, void* file, uint64_t position, void* buffer, size_t size,
                        size_t* out_size);
    /** @brief Closes a file from `open`. */
    void (*close)(void* user_data, void* file);
    /**
     * @brief Lists all files below the folder at `place` (UTF-8, `place_length`
     * bytes, with no terminating zero), also the ones in its subfolders. The
     * place can be empty: a pack with no folder in its place is in the working
     * folder.
     *
     * The host calls `callback(callback_data, path, path_length)` one time for
     * each file. The path starts at the folder, has `/` between its parts and
     * none at its start, for example `sound/step.wav`. `open` must find the file
     * at the place of the folder with this path after it, as the text above says.
     *
     * The host goes into the subfolders, because only the host knows which of
     * them are links. It must not go into a link to a folder: such a link can
     * lead back to a folder above it. The order of the files does not matter, and
     * the host does not have to check the path rules: the library sorts the
     * paths, and leaves out the ones that break the rules. The host can leave out
     * a path of more than RKPK_MAX_PATH_LENGTH bytes.
     *
     * When the callback gives a value that is not RKPK_LIST_CONTINUE, the host
     * stops and returns. The library then knows the reason, and the value that
     * the host returns does not matter.
     *
     * Returns RKPK_OK, also for a folder with no files, or:
     * - RKPK_ERROR_NOT_FOUND when there is no folder at the place, also when a
     *   file is there. The library goes on with the next source.
     * - RKPK_ERROR_OUT_OF_MEMORY when the host has no memory.
     * - RKPK_ERROR_FILE_READ when the host cannot read the folder or one of its
     *   subfolders. Each other value counts as this one.
     *
     * A file or a subfolder that another program deletes during the call is not
     * an error.
     */
    rkpk_result (*list)(void* user_data, const char* place, size_t place_length,
                        rkpk_list_callback callback, void* callback_data);
} rkpk_file_functions;

/* ------------------------------------------------------------------------
 * Context
 * ------------------------------------------------------------------------ */

/**
 * @brief A source list with its settings and its open files. The library has no
 * other state, so a host can make more than one context.
 *
 * Many threads can use one context at the same time. The library makes no
 * threads and has no locks:
 *
 * - From many threads at the same time: rkpk_file_load, rkpk_file_release,
 *   rkpk_file_open, rkpk_file_get_size, rkpk_file_read, rkpk_file_close and
 *   rkpk_file_list.
 * - Alone: rkpk_source_add, rkpk_source_remove and rkpk_context_destroy. No
 *   other thread uses the context during such a call. The host makes sure of
 *   that: the library does not find a mistake here.
 *
 * The allocator, the file functions and the lookup callback of the host must work
 * from many threads, too. docs/adr/0010-many-threads-with-one-context.md has the
 * reasons.
 */
typedef struct rkpk_context rkpk_context;

/**
 * @brief A callback that sees where a context looks for files, for example to
 * find out later which of them changed. The watch in rakit_pack_desktop.h gives
 * one.
 *
 * rkpk_file_load and rkpk_file_open look for a loose file next to a pack and for a
 * file in a folder source. They call the callback before each of these tries, on
 * the thread of the call, also when no file is there. There is no call for a file
 * in a pack, for the pack itself, and from rkpk_file_list. A search stops at the
 * first file that it finds, so there is no call for the sources before that one.
 *
 * This struct is frozen: it never changes, so it has no struct_size.
 */
typedef struct rkpk_lookup {
    /** @brief A value that the library gives back to the callback. */
    void* user_data;
    /**
     * @brief Gets the path exactly as the host gave it to the load or the open,
     * also with a `/` at its start, and the place that the library tries next with
     * the `open` function of the host. Both texts are UTF-8 with no terminating
     * zero, and they are valid only during the call.
     *
     * The callback cannot stop the search. It must not call functions of the same
     * context. When more than one thread uses a context, it must work from many
     * threads at the same time.
     */
    void (*callback)(void* user_data, const char* path, size_t path_length, const char* place,
                     size_t place_length);
} rkpk_lookup;

/** @brief The maximum number of open files when a description has 0. */
#define RKPK_DEFAULT_MAX_OPEN_FILES 64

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
    /**
     * @brief The largest number of files that can be open at the same time with
     * rkpk_file_open. 0 means RKPK_DEFAULT_MAX_OPEN_FILES. The context makes its
     * table for them at the start, with about 100 bytes for each file, and it
     * never grows. A load does not count.
     */
    uint32_t max_open_files;
    /**
     * @brief Sees each place where the library looks for a loose file or a file in
     * a folder source. It is optional: with a null callback, the library calls
     * nothing.
     */
    rkpk_lookup lookup;
} rkpk_context_desc;

/**
 * @brief Makes a context with no sources.
 *
 * @param desc The settings.
 * @param out_context Gets the new context on success, and null on failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT,
 * RKPK_ERROR_INVALID_STRUCT_SIZE (also for desc->files),
 * RKPK_ERROR_VERSION_MISMATCH or RKPK_ERROR_OUT_OF_MEMORY (also when the table
 * for desc->max_open_files is too large).
 */
RKPK_API rkpk_result rkpk_context_create(const rkpk_context_desc* desc, rkpk_context** out_context);

/**
 * @brief Destroys a context with its source list.
 *
 * Release all loaded files first: the context has the allocator that takes
 * their memory back. Close all open files, too: while one is open, the function
 * gives RKPK_ERROR_BUSY, and the host can still use the context.
 *
 * No other thread uses the context during the call.
 *
 * @param context The context, or null. A null context does nothing.
 * @return RKPK_OK, or RKPK_ERROR_BUSY.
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
 * Files can be open during the call, and they stay on their sources. No other
 * thread uses the context during the call.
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
 * While a file of the source is open, the function gives RKPK_ERROR_BUSY and
 * changes nothing. A loose file that a search found for a pack is a file of that
 * pack. No other thread uses the context during the call.
 *
 * @param context The context.
 * @param source The handle of the source.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT, RKPK_ERROR_INVALID_HANDLE or
 * RKPK_ERROR_BUSY.
 */
RKPK_API rkpk_result rkpk_source_remove(rkpk_context* context, rkpk_source source);

/* ------------------------------------------------------------------------
 * Files
 *
 * Many threads can call all of these functions at the same time.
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

/**
 * @brief Names one open file of a context. 0 is never a handle. When the host
 * closed the file, its handle gives RKPK_ERROR_INVALID_HANDLE, also after
 * another open.
 */
typedef uint64_t rkpk_file;

/**
 * @brief Opens a file to read parts of it, for example to stream music.
 *
 * The search is the one of rkpk_file_load, with the same path rules and the same
 * errors. The file then stays on the source that the search found, until
 * rkpk_file_close: a new loose file or a new source has an effect only at the
 * next open.
 *
 * An open makes no allocation in the library. A file in a pack does not call the
 * open function of the host for the pack, because the pack is open already.
 *
 * @param context The context.
 * @param path The path (UTF-8, `path_length` bytes, with no terminating
 * zero).
 * @param path_length The length of `path` in bytes.
 * @param out_file Gets the handle of the open file on success, and 0 on failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT, RKPK_ERROR_INVALID_PATH,
 * RKPK_ERROR_NOT_FOUND, RKPK_ERROR_FILE_READ, RKPK_ERROR_OUT_OF_MEMORY when the
 * file functions have no memory, or RKPK_ERROR_TOO_MANY_OPEN_FILES. The search
 * comes first, so a path with no file gives RKPK_ERROR_NOT_FOUND also when the
 * context has too many open files.
 */
RKPK_API rkpk_result rkpk_file_open(rkpk_context* context, const char* path, size_t path_length,
                                    rkpk_file* out_file);

/**
 * @brief Gives the size of an open file.
 *
 * It is the size at the open, and it does not change: rkpk_file_read never reads
 * after it, also when a loose file became larger.
 *
 * @param context The context.
 * @param file The handle of the open file.
 * @param out_size Gets the size in bytes on success, and 0 on failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT or
 * RKPK_ERROR_INVALID_HANDLE.
 */
RKPK_API rkpk_result rkpk_file_get_size(rkpk_context* context, rkpk_file file, uint64_t* out_size);

/**
 * @brief Reads a part of an open file into memory of the host.
 *
 * The file has no read position of its own, so more than one thread can read
 * from one open file at the same time, each at its own position.
 *
 * At the end of the file, the number of bytes is smaller than `size`, and at a
 * position at or after the end it is 0, with RKPK_OK. It can also be smaller
 * before the end when a loose file became smaller after the open. A pack that
 * ends too early is damaged, and gives RKPK_ERROR_FILE_READ.
 *
 * The function makes no checksum test, because the checksum is for all bytes of
 * the file. Only rkpk_file_load finds damaged bytes in a pack.
 *
 * @param context The context.
 * @param file The handle of the open file. No thread closes it during the call.
 * @param position The position of the first byte, from the start of the file.
 * Each value is allowed.
 * @param buffer Gets the bytes. It can be null when `size` is 0. After a
 * failure, its contents are not defined.
 * @param size The size of `buffer` in bytes. 0 reads nothing, and gives RKPK_OK
 * for an open file.
 * @param out_size Gets the number of bytes on success, and 0 on failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT, RKPK_ERROR_INVALID_HANDLE,
 * RKPK_ERROR_FILE_READ, or RKPK_ERROR_OUT_OF_MEMORY when the file functions have
 * no memory.
 */
RKPK_API rkpk_result rkpk_file_read(rkpk_context* context, rkpk_file file, uint64_t position,
                                    void* buffer, size_t size, size_t* out_size);

/**
 * @brief Closes an open file.
 *
 * The host must not close a file while another thread reads it or asks for its
 * size. When more than one thread closes the same handle, one of them gets
 * RKPK_OK, and the others get RKPK_ERROR_INVALID_HANDLE.
 *
 * @param context The context.
 * @param file The handle of the open file.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT or
 * RKPK_ERROR_INVALID_HANDLE.
 */
RKPK_API rkpk_result rkpk_file_close(rkpk_context* context, rkpk_file file);

/**
 * @brief Lists all files below a path, from all sources, for example to find the
 * missions of a game.
 *
 * The function calls `callback` one time for each path, also when more than one
 * source has a file there. The paths are in the order of their bytes, so
 * `/a-b.txt` comes before `/a.txt`, and `/a.txt` before `/a/b.txt`. Each path
 * starts with `/` and has the start path of its source, so the game can give it
 * to rkpk_file_load, which finds the file of the last source that has it.
 *
 * The list has the files in the subfolders too, but not the folders. A path that
 * names a file has no files below it.
 *
 * The loose files in the folder of a pack are in the list, but not with
 * RKPK_SOURCE_NO_LOOSE_FILES. With `/`, the list thus also has the other files of
 * that folder, for example the program and the pack itself, and the library
 * reads all of its subfolders. A game puts its files into a subfolder, and lists
 * only that one.
 *
 * The list leaves out a file whose name breaks the path rules of rkpk_file_load,
 * for example a name with a `:` on Linux, and a file whose path with the start
 * path is longer than RKPK_MAX_PATH_LENGTH. It does not go into a link to a
 * folder, but rkpk_file_load follows such a link. In a folder, the file functions
 * decide about uppercase and lowercase letters: Windows finds a folder with other
 * letters too, and the paths then have the letters of `path`.
 *
 * The library collects all paths before the first call of the callback, in memory
 * with RKPK_MEMORY_TAG_LIST. So an error comes with no call, and a file that the
 * callback makes or deletes does not change the running list. The callback can
 * load, open and read files, and start another list. It must not call
 * rkpk_source_add, rkpk_source_remove or rkpk_context_destroy for the same
 * context.
 *
 * @param context The context.
 * @param path The path of a folder (UTF-8, `path_length` bytes, with no
 * terminating zero). It can have a `/` at its end. An empty path, also null with
 * the length 0, and `/` mean all files.
 * @param path_length The length of `path` in bytes.
 * @param callback Gets each path. It gives RKPK_LIST_CONTINUE, or RKPK_LIST_STOP
 * for no more calls.
 * @param user_data A value for the callback.
 * @return RKPK_OK, also when the callback stops the list, when no source has the
 * folder and when there are no files. RKPK_ERROR_INVALID_ARGUMENT,
 * RKPK_ERROR_INVALID_PATH or RKPK_ERROR_OUT_OF_MEMORY. RKPK_ERROR_FILE_READ when
 * the file functions cannot read the folder in one of the sources.
 */
RKPK_API rkpk_result rkpk_file_list(rkpk_context* context, const char* path, size_t path_length,
                                    rkpk_list_callback callback, void* user_data);

#ifdef __cplusplus
}
#endif

#endif /* RAKIT_PACK_H */
