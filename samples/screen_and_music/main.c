/*
 * Shows a Rakit UI screen and plays music with Rakit Audio, all from one pack.
 *
 *     screen_and_music                      opens a window; close it to stop
 *     screen_and_music --frames N           draws N frames, shows the counts and stops
 *     screen_and_music --screenshot FILE    draws one frame to FILE (PNG) and stops
 *
 * The pack is data/player.rkpk in the folder of the program. The build makes it with
 * rakit-pack from the folder data/ next to this file. While the program runs, save a
 * changed copy of a file next to the pack, for example data/ui/player.css, and the screen
 * changes. Delete the copy, and the file of the pack is back.
 *
 * This file has the window, the input and the audio device. player.c has the screen and
 * the music. ui_files.c and audio_files.c connect Rakit UI and Rakit Audio to the pack.
 */
#include "player.h"
#include "rakit_audio_sdl3.h"
#include "rakit_ui_opengl.h"

#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <SDL3/SDL_opengl.h>

#define WINDOW_WIDTH 1280
#define WINDOW_HEIGHT 720
/* Used on a computer with no audio device. */
#define DEFAULT_SAMPLE_RATE 48000
#define DEFAULT_CHANNEL_COUNT 2

typedef struct program {
    SDL_Window* window;
    SDL_GLContext gl;
    rkui_opengl_renderer* renderer;
    player player;
    rkau_sdl3_device* device;
    Uint64 last_frame;
    int drawn;
    int has_failed;
} program;

static rkui_opengl_function get_function(const char* name) {
    return SDL_GL_GetProcAddress(name);
}

static int create_window(program* target, SDL_WindowFlags flags) {
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    target->window = SDL_CreateWindow("Rakit Pack: screen and music", WINDOW_WIDTH, WINDOW_HEIGHT,
                                      SDL_WINDOW_OPENGL | flags);
    target->gl = target->window != NULL ? SDL_GL_CreateContext(target->window) : NULL;
    if (target->gl == NULL) {
        SDL_Log("cannot make the OpenGL window: %s", SDL_GetError());
        return 0;
    }
    SDL_GL_SetSwapInterval(1);
    if (rkui_opengl_renderer_create(get_function, &target->renderer) != RKUI_OK) {
        SDL_Log("cannot make the renderer");
        return 0;
    }
    return 1;
}

/* Opens the pack, the screen and the music. A computer with no audio device shows the
 * screen with no sound. */
static int create_player(program* target) {
    player_desc desc = {0};
    const int has_audio =
        SDL_InitSubSystem(SDL_INIT_AUDIO) &&
        rkau_sdl3_get_default_format(&desc.sample_rate, &desc.channel_count) == RKAU_OK;
    if (!has_audio) {
        desc.sample_rate = DEFAULT_SAMPLE_RATE;
        desc.channel_count = DEFAULT_CHANNEL_COUNT;
    }
    char* pack = NULL;
    if (SDL_asprintf(&pack, "%sdata/player.rkpk", SDL_GetBasePath()) < 0) {
        return 0;
    }
    desc.pack = pack;
    const int is_ok =
        rkui_opengl_renderer_get_texture_interface(target->renderer, &desc.textures) == RKUI_OK &&
        player_create(&target->player, &desc);
    if (is_ok) {
        SDL_Log("pack: %s", pack);
    }
    SDL_free(pack);
    if (is_ok &&
        (!has_audio || rkau_sdl3_device_open(target->player.audio, desc.sample_rate,
                                             desc.channel_count, &target->device) != RKAU_OK)) {
        SDL_Log("no sound: %s", SDL_GetError());
    }
    return is_ok;
}

static int destroy_program(program* target) {
    /* The device calls rkau_context_render, so it goes first. */
    rkau_sdl3_device_close(target->device);
    const int is_closed = player_destroy(&target->player);
    /* The context of Rakit UI gave its textures back to the renderer. */
    rkui_opengl_renderer_destroy(target->renderer);
    SDL_GL_DestroyContext(target->gl);
    SDL_DestroyWindow(target->window);
    return is_closed;
}

/* Updates the player and draws it into the back buffer. */
static int draw(program* target, float delta_time, int width, int height) {
    if (!player_update(&target->player, SDL_GetTicksNS(), delta_time, width, height)) {
        return 0;
    }
    rkui_draw_list draw_list = {0};
    draw_list.struct_size = sizeof(draw_list);
    if (rkui_render(target->player.ui, &draw_list) != RKUI_OK ||
        rkui_opengl_renderer_upload(target->renderer, &draw_list) != RKUI_OK ||
        rkui_opengl_renderer_draw(target->renderer, (uint32_t)width, (uint32_t)height) != RKUI_OK) {
        SDL_Log("cannot draw the screen");
        return 0;
    }
    return 1;
}

static void show_frame(program* target) {
    const Uint64 now = SDL_GetTicksNS();
    const float delta_time = (float)(now - target->last_frame) / (float)SDL_NS_PER_SECOND;
    target->last_frame = now;
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(target->window, &width, &height);
    if (!draw(target, delta_time, SDL_max(width, 1), SDL_max(height, 1))) {
        target->has_failed = 1;
    }
    SDL_GL_SwapWindow(target->window);
    ++target->drawn;
    /* A window that nobody sees does not wait for the display. */
    if ((SDL_GetWindowFlags(target->window) & (SDL_WINDOW_MINIMIZED | SDL_WINDOW_OCCLUDED)) != 0) {
        SDL_Delay(10);
    }
}

/* Windows does not return from SDL_PollEvent while the user moves or resizes the window.
 * SDL calls this function during that time, so the music gets its next parts. */
static bool SDLCALL show_frame_during_resize(void* user_data, SDL_Event* event) {
    if (event->type == SDL_EVENT_WINDOW_EXPOSED && event->window.data1 == 1) {
        show_frame(user_data);
    }
    return true;
}

static void send_key(rkui_context* ui, const SDL_KeyboardEvent* event) {
    if (event->key == SDLK_RETURN || event->key == SDLK_SPACE) {
        if (!event->repeat) {
            rkui_accept(ui, event->down ? 1 : 0, NULL);
        }
    } else if (event->down && event->key == SDLK_TAB) {
        rkui_navigate(ui, RKUI_NAV_NEXT, NULL);
    }
}

static void send_event(const program* target, const SDL_Event* event) {
    rkui_context* ui = target->player.ui;
    const float density = SDL_GetWindowPixelDensity(target->window);
    switch (event->type) {
    case SDL_EVENT_KEY_DOWN:
    case SDL_EVENT_KEY_UP:
        send_key(ui, &event->key);
        break;
    case SDL_EVENT_MOUSE_MOTION:
        rkui_pointer_move(ui, event->motion.x * density, event->motion.y * density, NULL);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
    case SDL_EVENT_MOUSE_BUTTON_UP:
        if (event->button.button == SDL_BUTTON_LEFT) {
            rkui_pointer_move(ui, event->button.x * density, event->button.y * density, NULL);
            rkui_pointer_button(ui, RKUI_POINTER_BUTTON_PRIMARY, event->button.down ? 1 : 0, NULL);
        }
        break;
    case SDL_EVENT_WINDOW_MOUSE_LEAVE:
        rkui_pointer_leave(ui, NULL);
        break;
    default:
        break;
    }
}

/* Shows the window until it closes, or for `frames` frames when that is not 0. */
static int run_window(program* target, int frames) {
    SDL_AddEventWatch(show_frame_during_resize, target);
    target->last_frame = SDL_GetTicksNS();
    int is_open = 1;
    while (is_open && !target->has_failed && (frames == 0 || target->drawn < frames)) {
        SDL_Event event;
        while (SDL_PollEvent(&event)) {
            send_event(target, &event);
            if (event.type == SDL_EVENT_QUIT) {
                is_open = 0;
            }
        }
        show_frame(target);
    }
    SDL_RemoveEventWatch(show_frame_during_resize, target);
    SDL_Log("%d frames, %d parts of the music, %d late, %d problems", target->drawn,
            (int)target->player.parts, (int)target->player.late_parts, target->player.problems);
    return !target->has_failed;
}

/* Draws one frame and saves it. */
static int save_screenshot(program* target, const char* file) {
    typedef void(APIENTRY * read_pixels_function)(GLint x, GLint y, GLsizei width, GLsizei height,
                                                  GLenum format, GLenum type, void* pixels);
    const read_pixels_function read_pixels =
        (read_pixels_function)SDL_GL_GetProcAddress("glReadPixels");
    int width = 0;
    int height = 0;
    SDL_GetWindowSizeInPixels(target->window, &width, &height);
    /* The bars of the screen move, so the second frame shows them at some height. */
    if (read_pixels == NULL || !draw(target, 0.0f, width, height) ||
        !draw(target, 0.3f, width, height)) {
        return 0;
    }
    SDL_Surface* surface = SDL_CreateSurface(width, height, SDL_PIXELFORMAT_RGBA32);
    int is_ok = 0;
    if (surface != NULL && surface->pitch == width * 4) {
        read_pixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, surface->pixels);
        /* The first row of OpenGL is the lowest one. */
        is_ok = SDL_FlipSurface(surface, SDL_FLIP_VERTICAL) && SDL_SavePNG(surface, file);
    }
    SDL_DestroySurface(surface);
    if (!is_ok) {
        SDL_Log("cannot save %s: %s", file, SDL_GetError());
    }
    return is_ok;
}

/* Gives the number of frames in `text`, from 1 to 1,000,000, or 0 for a wrong text. */
static int read_frames(const char* text) {
    char* end = NULL;
    const long frames = SDL_strtol(text, &end, 10);
    return *end == '\0' && frames >= 1 && frames <= 1000000 ? (int)frames : 0;
}

int main(int argc, char** argv) {
    const char* screenshot = NULL;
    int frames = 0;
    int is_usage_right = argc == 1;
    if (argc == 3 && SDL_strcmp(argv[1], "--frames") == 0) {
        frames = read_frames(argv[2]);
        is_usage_right = frames != 0;
    } else if (argc == 3 && SDL_strcmp(argv[1], "--screenshot") == 0) {
        screenshot = argv[2];
        is_usage_right = 1;
    }
    if (!is_usage_right) {
        SDL_Log("usage: screen_and_music [--frames N | --screenshot FILE]");
        return 2;
    }
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        SDL_Log("cannot start SDL: %s", SDL_GetError());
        return 1;
    }
    /* Too large for the stack of some systems. */
    static program sample;
    const SDL_WindowFlags flags = screenshot != NULL
                                      ? SDL_WINDOW_HIDDEN
                                      : SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY;
    int is_ok = create_window(&sample, flags) && create_player(&sample);
    if (is_ok) {
        is_ok =
            screenshot != NULL ? save_screenshot(&sample, screenshot) : run_window(&sample, frames);
    }
    is_ok = is_ok && sample.player.problems == 0;
    is_ok = destroy_program(&sample) && is_ok;
    SDL_Quit();
    return is_ok ? 0 : 1;
}
