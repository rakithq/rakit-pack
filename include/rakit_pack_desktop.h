/*
 * Rakit Pack desktop part: public C API.
 *
 * Optional helpers for desktop hosts (Windows, Linux, macOS). This is the only
 * module of Rakit Pack that calls the operating system. It follows the rules
 * in docs/c-api-rules.md. It must compile as C11 and as C++.
 */
#ifndef RAKIT_PACK_DESKTOP_H
#define RAKIT_PACK_DESKTOP_H

#include "rakit_pack.h"

#if defined(RKPK_DESKTOP_SHARED)
#if defined(_WIN32)
#if defined(RKPK_DESKTOP_BUILD)
#define RKPK_DESKTOP_API __declspec(dllexport)
#else
#define RKPK_DESKTOP_API __declspec(dllimport)
#endif
#else
#define RKPK_DESKTOP_API __attribute__((visibility("default")))
#endif
#else
#define RKPK_DESKTOP_API
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Gives file functions that read from the file system of the operating
 * system, for rkpk_context_desc.files.
 *
 * @code
 * rkpk_file_functions files = {0};
 * files.struct_size = sizeof(files);
 * rkpk_desktop_files_get_functions(&files);
 * @endcode
 *
 * A place is UTF-8, absolute or relative to the working directory of the
 * program. The functions have no state of their own, so any number of
 * contexts and threads can use them at the same time.
 *
 * - An open gives RKPK_ERROR_NOT_FOUND when there is no file at the place,
 *   when a folder is there, and when the place has a name that a file of the
 *   operating system cannot have, for example the device name `nul` on Windows.
 * - On Windows, an open gives RKPK_ERROR_NOT_FOUND for a place of more than
 *   259 characters, also when the file is there. An absolute place that starts
 *   with `\\?\` has no such limit, for example `\\?\C:\game\data`. There is also
 *   no limit when long paths are on in the manifest of the program and in the
 *   system.
 * - It gives RKPK_ERROR_FILE_READ when the program cannot open the file, for
 *   example with no permission, for a device or a pipe on Linux and macOS, and
 *   for a place with a zero byte or, on Windows, a place that is not valid
 *   UTF-8.
 * - An open needs memory for the place, from the C heap, and gives it back
 *   before it returns. On Windows, an open file also has a small block from the
 *   C heap until its close.
 * - Many threads can read one open file at the same time. On Windows, the file
 *   then has more than one handle of the system, 32 at most, until its close.
 * - Another program can write, rename or delete a file while it is open.
 * - A list gives files and links to files. It does not go into a link to a folder
 *   below the listed one, also not into a junction on Windows. When the place of
 *   the listed folder is a link itself, the list follows it, as an open does.
 * - A list leaves out what an open would not find: a broken link, a device or a
 *   pipe, and a file whose place is too long for the operating system. It also
 *   leaves out a name that has no UTF-8 form, which Windows allows.
 * - A list gives RKPK_ERROR_FILE_READ when the program cannot read the folder or
 *   one of its subfolders, for example with no permission. It uses the C heap,
 *   and gives all memory back before it returns.
 *
 * @param out_functions Gets the functions. Set its struct_size first. On
 * failure, the fields after struct_size are zero, as far as struct_size
 * covers them. A struct_size of 0 covers no field.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT or
 * RKPK_ERROR_INVALID_STRUCT_SIZE.
 */
RKPK_DESKTOP_API rkpk_result rkpk_desktop_files_get_functions(rkpk_file_functions* out_functions);

/**
 * @brief A watch of loose files and of files in folder sources, so that a game can
 * load a changed file again while it runs.
 *
 * Its lookup callback records each path that the game loads or opens, with each
 * place where the library looks for the file, also when no file is there. A poll
 * gives the paths whose file changed, appeared or disappeared. So the poll reports a
 * new loose file that replaces a file from a pack, and reports the path again when
 * someone deletes the loose file.
 *
 * The watch does not report a file that the game never asked for. After a change,
 * the game can call rkpk_file_list again to find new files. The watch also does not
 * see a change of a pack.
 *
 * The watch is for the time of development. It keeps each record until
 * rkpk_desktop_watch_destroy, and a poll asks the operating system for the state of
 * each recorded place. With many thousands of files, poll less often, for example
 * ten times in a second. The watch gets its memory from the C heap.
 *
 * More than one context can use one watch. The poll then does not tell which
 * context looked for a path.
 *
 * Many threads can load files with the lookup callback of one watch at the same
 * time, also during a poll. The watch has a lock for this, so a load can wait until
 * a poll has looked at all places. The watch does not hold the lock while it calls
 * the game.
 */
typedef struct rkpk_desktop_watch rkpk_desktop_watch;

/**
 * @brief Makes a watch with no records.
 *
 * @code
 * rkpk_desktop_watch* watch = NULL;
 * rkpk_desktop_watch_create(&watch);
 * rkpk_desktop_watch_get_lookup(watch, &desc.lookup);
 * rkpk_context_create(&desc, &context);
 * @endcode
 *
 * @param out_watch Gets the new watch on success, and null on failure.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT or RKPK_ERROR_OUT_OF_MEMORY.
 */
RKPK_DESKTOP_API rkpk_result rkpk_desktop_watch_create(rkpk_desktop_watch** out_watch);

/**
 * @brief Destroys a watch.
 *
 * Destroy the contexts that use its lookup callback first, because a load in them
 * calls the watch. No poll runs during the call, so a function that a poll calls
 * must not destroy the watch.
 *
 * @param watch The watch, or null. A null watch does nothing.
 * @return RKPK_OK.
 */
RKPK_DESKTOP_API rkpk_result rkpk_desktop_watch_destroy(rkpk_desktop_watch* watch);

/**
 * @brief Gives the lookup callback of a watch, for rkpk_context_desc.lookup.
 *
 * The places must be the ones of rkpk_desktop_files_get_functions: the watch looks
 * for the files at the same places of the operating system.
 *
 * The callback needs memory for a new record. With no memory, the load still works,
 * but the watch does not know the file. The next poll then gives
 * RKPK_ERROR_OUT_OF_MEMORY.
 *
 * @param watch The watch.
 * @param out_lookup Gets the callback. On failure, it gets all zero.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT.
 */
RKPK_DESKTOP_API rkpk_result rkpk_desktop_watch_get_lookup(rkpk_desktop_watch* watch,
                                                           rkpk_lookup* out_lookup);

/**
 * @brief Gets the path of one changed file from rkpk_desktop_watch_poll.
 *
 * It can load files, also the changed one.
 *
 * @param user_data The value that came with the callback.
 * @param path The path (UTF-8, `path_length` bytes, with no terminating zero),
 * exactly as the game gave it to the load or the open. It is valid only during the
 * call.
 * @param path_length The length of `path` in bytes.
 */
typedef void (*rkpk_desktop_changed_callback)(void* user_data, const char* path,
                                              size_t path_length);

/**
 * @brief Finds the files that changed, and calls `callback` for the path of each
 * one.
 *
 * Call it one time in each frame. A file counts as changed when it appears or
 * disappears, or when it has another size or another time of its last change, and
 * when it then stays the same for 100 ms: an editor can write a file in more than
 * one step. A folder counts as no file. The poll sees a change only when it runs, so
 * the report of a change needs two polls.
 *
 * Each change comes one time, also when the game loaded the changed file before the
 * report. When more than one place of a path changed, for example in two sources,
 * one poll gives the path one time. When the game uses two paths for one file, for
 * example `a.txt` and `/a.txt`, the poll gives both.
 *
 * When a load of a changed file gives RKPK_ERROR_FILE_READ, the game must try again
 * later: another program can still have the file locked, and the end of a lock is no
 * change of the file.
 *
 * The poll first collects all paths, and then calls the game. One poll runs at a
 * time: a poll from `callback`, or from another thread while a poll runs, does
 * nothing and gives RKPK_OK. A later poll finds the changes that it did not look
 * for.
 *
 * @param watch The watch.
 * @param callback Gets each path, on the thread of the poll.
 * @param user_data A value for the callback.
 * @return RKPK_OK, or RKPK_ERROR_INVALID_ARGUMENT. RKPK_ERROR_OUT_OF_MEMORY when
 * the watch had no memory for a record since the last poll: the poll still gave all
 * changes that it found, but the watch does not know one of the files. The next load
 * of that file tries to record it again.
 */
RKPK_DESKTOP_API rkpk_result rkpk_desktop_watch_poll(rkpk_desktop_watch* watch,
                                                     rkpk_desktop_changed_callback callback,
                                                     void* user_data);

#ifdef __cplusplus
}
#endif

#endif /* RAKIT_PACK_DESKTOP_H */
