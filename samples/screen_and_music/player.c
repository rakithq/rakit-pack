/*
 * The music player of the sample: see player.h.
 */
#include "player.h"

#include "rakit_audio_debug.h"
#include "ui_files.h"

#include <SDL3/SDL.h>
#include <stddef.h>

/* The paths of the sample. No code of the sample knows if a file comes from the pack or
 * from a loose file. */
static const char screen_path[] = "ui/player.html";
static const char events_path[] = "audio/events.toml";

static void* allocate_ui(void* user_data, size_t size, size_t alignment, rkui_memory_tag tag) {
    (void)user_data;
    (void)tag;
    return SDL_aligned_alloc(alignment, size);
}

static void deallocate_ui(void* user_data, void* memory, size_t size, size_t alignment,
                          rkui_memory_tag tag) {
    (void)user_data;
    (void)size;
    (void)alignment;
    (void)tag;
    SDL_aligned_free(memory);
}

static void* allocate_audio(void* user_data, size_t size, size_t alignment, rkau_memory_tag tag) {
    (void)user_data;
    (void)tag;
    return SDL_aligned_alloc(alignment, size);
}

static void deallocate_audio(void* user_data, void* memory, size_t size, size_t alignment,
                             rkau_memory_tag tag) {
    (void)user_data;
    (void)size;
    (void)alignment;
    (void)tag;
    SDL_aligned_free(memory);
}

static void report_ui(void* user_data, const rkui_diagnostic* diagnostic) {
    player* target = user_data;
    ++target->problems;
    SDL_Log("%.*s:%u:%u: %.*s", (int)diagnostic->file_length, diagnostic->file,
            (unsigned)diagnostic->line, (unsigned)diagnostic->column,
            (int)diagnostic->message_length, diagnostic->message);
}

static void report_audio(void* user_data, const rkau_diagnostic* diagnostic) {
    player* target = user_data;
    ++target->problems;
    SDL_Log("%.*s:%u:%u: %.*s", (int)diagnostic->file_length, diagnostic->file,
            (unsigned)diagnostic->line, (unsigned)diagnostic->column,
            (int)diagnostic->message_length, diagnostic->message);
}

static int check(player* target, int is_ok, const char* what) {
    if (!is_ok) {
        ++target->problems;
        SDL_Log("cannot %s", what);
    }
    return is_ok;
}

/* ---- Music ---- */

static int play_event(player* target, const char* name, size_t name_length,
                      rkau_instance* out_instance) {
    rkau_event_id event = 0;
    return rkau_event_find(target->audio, name, name_length, &event) == RKAU_OK &&
           rkau_event_play(target->audio, event, out_instance) == RKAU_OK;
}

static int create_audio(player* target, const player_desc* desc) {
    if (!audio_files_start(&target->loading, target->files.context)) {
        return 0;
    }
    rkau_context_desc audio = {0};
    audio.struct_size = sizeof(audio);
    audio.version = RKAU_VERSION;
    audio.sample_rate = desc->sample_rate;
    audio.channel_count = desc->channel_count;
    audio.allocator.allocate = allocate_audio;
    audio.allocator.deallocate = deallocate_audio;
    audio.diagnostics.user_data = target;
    audio.diagnostics.report = report_audio;
    audio.files = audio_files_get_interface(&target->loading);
    /* The parts ahead hold about 8 seconds of the music, so a slow frame or a slow disk
     * makes no gap. */
    audio.streams = audio_files_get_streams(&target->loading);
    target->is_playing =
        check(target, rkau_context_create(&audio, &target->audio) == RKAU_OK, "start the audio") &&
        check(target,
              rkau_event_file_load(target->audio, events_path, SDL_strlen(events_path)) == RKAU_OK,
              "load the sounds") &&
        check(target, play_event(target, "music", 5, &target->music), "play the music");
    return target->is_playing;
}

void player_toggle_music(player* target) {
    if (rkau_instance_set_paused(target->audio, target->music, target->is_playing) == RKAU_OK) {
        target->is_playing = !target->is_playing;
    }
}

/* ---- Screen ---- */

/* The HTML calls this with data-on-click="toggle_music()". */
static void toggle_music(void* user_data, const rkui_call* call) {
    (void)call;
    player_toggle_music(user_data);
}

/* The CSS gives the name of an event with -rk-sound-press. */
static void play_ui_sound(void* user_data, const rkui_sound* sound) {
    player* target = user_data;
    rkau_instance instance = 0;
    check(target, play_event(target, sound->name, sound->name_length, &instance),
          "play a sound of the screen");
}

static int bind_values(player* target) {
    const struct {
        const char* name;
        rkui_binding_type type;
        const void* data;
    } values[] = {
        {"playing", RKUI_BINDING_BOOLEAN, &target->is_playing},
        {"changed", RKUI_BINDING_BOOLEAN, &target->has_change},
        {"parts", RKUI_BINDING_INT32, &target->parts},
        {"late_parts", RKUI_BINDING_INT32, &target->late_parts},
        {"time", RKUI_BINDING_STRING, target->time},
        {"change", RKUI_BINDING_STRING, target->change},
    };
    rkui_model model = 0;
    if (rkui_model_create(target->ui, "player", 6, &model) != RKUI_OK) {
        return 0;
    }
    for (size_t index = 0; index < SDL_arraysize(values); ++index) {
        rkui_binding binding = {0};
        binding.struct_size = sizeof(binding);
        binding.type = values[index].type;
        binding.data = values[index].data;
        if (rkui_model_bind(target->ui, model, values[index].name, SDL_strlen(values[index].name),
                            &binding) != RKUI_OK) {
            return 0;
        }
    }
    return rkui_register_function(target->ui, "toggle_music", 12, toggle_music, target) == RKUI_OK;
}

static int create_screen(player* target, const player_desc* desc) {
    rkui_context_desc ui = {0};
    ui.struct_size = sizeof(ui);
    ui.version = RKUI_VERSION;
    ui.allocator.allocate = allocate_ui;
    ui.allocator.deallocate = deallocate_ui;
    ui.diagnostics.user_data = target;
    ui.diagnostics.report = report_ui;
    ui.sounds.user_data = target;
    ui.sounds.play = play_ui_sound;
    ui.textures = desc->textures;
    ui.files = ui_files_get_interface(target->files.context);
    return check(target, rkui_context_create(&ui, &target->ui) == RKUI_OK && bind_values(target),
                 "start the user interface") &&
           check(target,
                 rkui_document_load(target->ui, screen_path, SDL_strlen(screen_path),
                                    &target->screen) == RKUI_OK,
                 "load the screen");
}

/* ---- Player ---- */

int player_create(player* target, const player_desc* desc) {
    SDL_zerop(target);
    return game_files_open(&target->files, desc->pack) && create_audio(target, desc) &&
           create_screen(target, desc);
}

/* Shows a changed file. Both libraries keep the old data when a file has an error, and do
 * nothing for a file that they do not use. */
static int load_again(void* user_data, const char* path, size_t path_length) {
    player* target = user_data;
    const rkui_result ui = rkui_file_changed(target->ui, path, path_length);
    const rkau_result audio = rkau_file_changed(target->audio, path, path_length);
    if (ui == RKUI_ERROR_FILE_READ || audio == RKAU_ERROR_FILE_READ) {
        return 0;
    }
    SDL_Log("changed: %.*s", (int)path_length, path);
    SDL_snprintf(target->change, sizeof(target->change), "%.*s", (int)path_length, path);
    target->has_change = 1;
    return 1;
}

static void update_values(player* target) {
    double position = 0.0;
    rkau_instance_get_play_position(target->audio, target->music, &position);
    const int seconds = (int)position;
    SDL_snprintf(target->time, sizeof(target->time), "%d:%02d", seconds / 60, seconds % 60);
    target->parts = SDL_GetAtomicInt(&target->loading.parts);
    rkau_debug_counters counters = {0};
    counters.struct_size = sizeof(counters);
    if (rkau_debug_get_counters(target->audio, &counters) == RKAU_OK) {
        target->late_parts = (int32_t)counters.stream_underruns;
    }
}

int player_update(player* target, uint64_t now, float delta_time, int width, int height) {
    game_files_update(&target->files, now, load_again, target);
    /* The audio library asks the loading thread for the next parts here. */
    if (!check(target, rkau_context_update(target->audio, delta_time) == RKAU_OK,
               "update the audio")) {
        return 0;
    }
    update_values(target);
    rkui_viewport viewport = {0};
    viewport.struct_size = sizeof(viewport);
    viewport.width = (float)width;
    viewport.height = (float)height;
    return check(target,
                 rkui_set_viewport(target->ui, &viewport) == RKUI_OK &&
                     rkui_update(target->ui, delta_time) == RKUI_OK,
                 "update the screen");
}

int player_destroy(player* target) {
    rkui_context_destroy(target->ui);
    target->ui = NULL;
    /* First all reads end, then the audio library closes its files, and then the pack can
     * close. */
    audio_files_stop(&target->loading);
    const int is_audio_closed = rkau_context_destroy(target->audio) == RKAU_OK;
    target->audio = NULL;
    return game_files_close(&target->files) && is_audio_closed;
}
