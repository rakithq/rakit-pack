/*
 * Connects Rakit UI to Rakit Pack: the HTML, CSS, fonts and images come from the
 * sources of a context of Rakit Pack.
 *
 * Rakit UI puts the folder of the HTML or CSS file in front of a relative path, and keeps
 * a ".." in it. Rakit Pack refuses such a path. So the fonts and the images are in folders
 * below the folder of the HTML and CSS files.
 */
#ifndef UI_FILES_H
#define UI_FILES_H

#include "rakit_pack.h"
#include "rakit_ui.h"

/* Gives the file interface for rkui_context_desc.files. The context of Rakit Pack must
 * live longer than the context of Rakit UI. */
rkui_file_interface ui_files_get_interface(rkpk_context* context);

#endif
