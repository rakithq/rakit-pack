/*
 * The music player of the sample: the screen, the music and their files. It knows no
 * window, no GPU and no audio device, so that the test can use it too.
 */
#ifndef PLAYER_H
#define PLAYER_H

#include "audio_files.h"
#include "game_files.h"
#include "rakit_audio.h"
#include "rakit_ui.h"

#include <stdint.h>

typedef struct player {
    game_files files;
    audio_files loading;
    rkau_context* audio;
    rkau_instance music;
    rkui_context* ui;
    rkui_document screen;
    /* The errors and warnings about files, and the failed calls. */
    int problems;
    /* The values that the screen shows. */
    uint8_t is_playing;
    uint8_t has_change;
    int32_t parts;
    int32_t late_parts;
    char time[16];
    char change[RKPK_MAX_PATH_LENGTH + 1];
} player;

typedef struct player_desc {
    /* The place of the pack. */
    const char* pack;
    /* The textures of the renderer. All zero: the screen has no text and no images. */
    rkui_texture_interface textures;
    uint32_t sample_rate;
    uint32_t channel_count;
} player_desc;

/* Opens the pack, loads the screen and starts the music. `target` must not move after
 * that. Gives 0 on failure: then call player_destroy too. */
int player_create(player* target, const player_desc* desc);

/* Runs one frame. `now` is the time in nanoseconds, from any start, and `delta_time` the
 * time since the last frame in seconds. Gives 0 on failure. */
int player_update(player* target, uint64_t now, float delta_time, int width, int height);

/* Pauses the music, or plays it again. */
void player_toggle_music(player* target);

/* Stop the calls of rkau_context_render first. Gives 0 when something did not close. */
int player_destroy(player* target);

#endif
