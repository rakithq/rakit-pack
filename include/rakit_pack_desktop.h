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

#ifdef __cplusplus
}
#endif

#endif /* RAKIT_PACK_DESKTOP_H */
