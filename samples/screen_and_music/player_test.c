/*
 * Tests the player of the sample with its real pack, but with no window, no GPU and no
 * audio device.
 *
 *     screen_and_music_test PACK FOLDER
 *
 * The test copies the pack into FOLDER, and puts the loose files next to the copy.
 */
#include "player.h"

#include <SDL3/SDL.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif

#define SAMPLE_RATE 48000
#define CHANNEL_COUNT 2
/* 0.1 seconds. */
#define BLOCK_FRAMES 4800
/* The music has 32 seconds, so this goes past the end of its loop. */
#define BLOCK_COUNT 400
/* A slow computer needs some time until the watch sees a change. */
#define LONGEST_WAIT (10 * SDL_NS_PER_SECOND)

static int failures;

static void expect(int is_ok, const char* what, int line) {
    if (!is_ok) {
        printf("player_test.c:%d: failed: %s\n", line, what);
        ++failures;
    }
}

#define EXPECT(condition) expect((condition), #condition, __LINE__)

/* ---- The host of the player ---- */

static const char* folder;
static player sample;

static rkui_result create_texture(void* user_data, uint32_t width, uint32_t height,
                                  rkui_texture_format format, uint64_t* out_texture) {
    (void)user_data;
    (void)width;
    (void)height;
    (void)format;
    *out_texture = 1;
    return RKUI_OK;
}

static void update_texture(void* user_data, uint64_t texture, uint32_t x, uint32_t y,
                           uint32_t width, uint32_t height, const void* data, size_t row_pitch) {
    (void)user_data;
    (void)texture;
    (void)x;
    (void)y;
    (void)width;
    (void)height;
    (void)data;
    (void)row_pitch;
}

static void destroy_texture(void* user_data, uint64_t texture) {
    (void)user_data;
    (void)texture;
}

static int open_player(void) {
    char pack[1024];
    snprintf(pack, sizeof(pack), "%s/player.rkpk", folder);
    player_desc desc = {0};
    desc.pack = pack;
    desc.textures.create = create_texture;
    desc.textures.update = update_texture;
    desc.textures.destroy = destroy_texture;
    desc.sample_rate = SAMPLE_RATE;
    desc.channel_count = CHANNEL_COUNT;
    return player_create(&sample, &desc) &&
           player_update(&sample, SDL_GetTicksNS(), 0.0f, 1280, 720);
}

/* Runs frames until `is_done` gives 1. Gives 0 when that takes too long. */
static int run_until(int (*is_done)(void)) {
    const Uint64 end = SDL_GetTicksNS() + LONGEST_WAIT;
    while (SDL_GetTicksNS() < end) {
        if (!player_update(&sample, SDL_GetTicksNS(), 0.016f, 1280, 720)) {
            return 0;
        }
        if (is_done()) {
            return 1;
        }
        SDL_Delay(5);
    }
    return 0;
}

static void get_loose_place(char* place, size_t size, const char* path) {
    snprintf(place, size, "%s/%s", folder, path);
}

static void write_loose_file(const char* path, const char* text) {
    char place[1024];
    get_loose_place(place, sizeof(place), path);
    EXPECT(SDL_SaveFile(place, text, strlen(text)));
}

static void remove_loose_file(const char* path) {
    char place[1024];
    get_loose_place(place, sizeof(place), path);
    EXPECT(SDL_RemovePath(place));
}

/* ---- What the player sees ---- */

static float get_cover_width(void) {
    rkui_element cover = 0;
    rkui_element_layout layout = {0};
    layout.struct_size = sizeof(layout);
    rkui_document_query_selector(sample.ui, sample.screen, ".cover", 6, &cover);
    rkui_element_get_layout(sample.ui, cover, &layout);
    return layout.border_box.width;
}

static int is_title(const char* text) {
    rkui_element title = 0;
    char shown[64] = "";
    size_t length = 0;
    rkui_document_find_element_by_id(sample.ui, sample.screen, "title", 5, &title);
    rkui_element_get_text(sample.ui, title, shown, sizeof(shown), &length);
    return strcmp(shown, text) == 0;
}

/* 22rem of 18 px. */
static int has_cover_of_pack(void) {
    return fabsf(get_cover_width() - 396.0f) < 0.5f;
}

static int has_loose_cover(void) {
    return fabsf(get_cover_width() - 123.0f) < 0.5f;
}

static int has_title_of_pack(void) {
    return is_title("Night Drive");
}

static int has_loose_title(void) {
    return is_title("A loose title");
}

/* ---- Tests ---- */

static void test_screen_from_the_pack(void) {
    EXPECT(open_player());
    EXPECT(has_cover_of_pack());
    EXPECT(has_title_of_pack());
    EXPECT(sample.is_playing);
    /* A missing font, image or sound gives a warning. */
    EXPECT(sample.problems == 0);
    EXPECT(player_destroy(&sample));
}

static void test_loose_files(void) {
    EXPECT(open_player());
    write_loose_file("ui/player.css", ".cover { width: 123px; }");
    EXPECT(run_until(has_loose_cover));
    EXPECT(strcmp(sample.change, "ui/player.css") == 0);
    remove_loose_file("ui/player.css");
    EXPECT(run_until(has_cover_of_pack));

    write_loose_file("ui/player.html",
                     "<html><head><link rel=\"stylesheet\" href=\"player.css\"></head>"
                     "<body><h1 id=\"title\">A loose title</h1></body></html>");
    EXPECT(run_until(has_loose_title));
    remove_loose_file("ui/player.html");
    EXPECT(run_until(has_title_of_pack));
    EXPECT(run_until(has_cover_of_pack));
    EXPECT(sample.problems == 0);
    EXPECT(player_destroy(&sample));
}

static void test_broken_loose_file_keeps_the_screen(void) {
    EXPECT(open_player());
    write_loose_file("ui/player.html", "<html><body><h1 id=\"title\">Broken</body>");
    const Uint64 end = SDL_GetTicksNS() + LONGEST_WAIT;
    while (sample.problems == 0 && SDL_GetTicksNS() < end) {
        EXPECT(player_update(&sample, SDL_GetTicksNS(), 0.016f, 1280, 720));
        SDL_Delay(5);
    }
    EXPECT(sample.problems > 0);
    EXPECT(has_title_of_pack());
    remove_loose_file("ui/player.html");
    EXPECT(player_destroy(&sample));
}

/* Runs frames for a time that is longer than the watch needs. */
static void run_frames_for(Uint64 time) {
    const Uint64 end = SDL_GetTicksNS() + time;
    while (SDL_GetTicksNS() < end) {
        EXPECT(player_update(&sample, SDL_GetTicksNS(), 0.016f, 1280, 720));
        SDL_Delay(5);
    }
}

/* An editor can lock a file while it saves it. The watch reports the change one time, and
 * the player must show the file when the lock is gone. */
static void test_locked_loose_file(void) {
    char place[1024];
    get_loose_place(place, sizeof(place), "ui/player.css");
    EXPECT(open_player());
    write_loose_file("ui/player.css", ".cover { width: 123px; }");
#ifdef _WIN32
    const HANDLE lock =
        CreateFileA(place, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    EXPECT(lock != INVALID_HANDLE_VALUE);
#else
    if (geteuid() == 0) {
        printf("no test of a locked file: the user root can read each file\n");
        remove_loose_file("ui/player.css");
        EXPECT(player_destroy(&sample));
        return;
    }
    EXPECT(chmod(place, 0) == 0);
#endif
    run_frames_for(SDL_NS_PER_SECOND);
    EXPECT(sample.files.waiting_count == 1);
    EXPECT(has_cover_of_pack());
    EXPECT(sample.problems == 0);
#ifdef _WIN32
    CloseHandle(lock);
#else
    EXPECT(chmod(place, 0644) == 0);
#endif
    EXPECT(run_until(has_loose_cover));
    EXPECT(sample.files.waiting_count == 0);
    remove_loose_file("ui/player.css");
    EXPECT(run_until(has_cover_of_pack));
    EXPECT(player_destroy(&sample));
}

/* ---- Music ---- */

static void* allocate(void* user_data, size_t size, size_t alignment, rkau_memory_tag tag) {
    (void)user_data;
    (void)tag;
    return SDL_aligned_alloc(alignment, size);
}

static void deallocate(void* user_data, void* memory, size_t size, size_t alignment,
                       rkau_memory_tag tag) {
    (void)user_data;
    (void)size;
    (void)alignment;
    (void)tag;
    SDL_aligned_free(memory);
}

/* Renders the music with the full file in memory: with no stream interface, Rakit Audio
 * does not read parts. */
static int render_from_memory(float* samples) {
    rkau_context* audio = NULL;
    rkau_event_id event = 0;
    rkau_instance music = 0;
    rkau_context_desc desc = {0};
    desc.struct_size = sizeof(desc);
    desc.version = RKAU_VERSION;
    desc.sample_rate = SAMPLE_RATE;
    desc.channel_count = CHANNEL_COUNT;
    desc.allocator.allocate = allocate;
    desc.allocator.deallocate = deallocate;
    desc.files = audio_files_get_interface(&sample.loading);
    int is_ok = rkau_context_create(&desc, &audio) == RKAU_OK &&
                rkau_event_file_load(audio, "audio/events.toml", 17) == RKAU_OK &&
                rkau_event_find(audio, "music", 5, &event) == RKAU_OK &&
                rkau_event_play(audio, event, &music) == RKAU_OK;
    for (int block = 0; is_ok && block < BLOCK_COUNT; ++block) {
        is_ok = rkau_context_update(audio, 0.1f) == RKAU_OK &&
                rkau_context_render(audio, samples + (size_t)block * BLOCK_FRAMES * CHANNEL_COUNT,
                                    BLOCK_FRAMES) == RKAU_OK;
    }
    return rkau_context_destroy(audio) == RKAU_OK && is_ok;
}

static size_t find_sound(const float* samples, size_t count) {
    size_t index = 0;
    while (index < count && samples[index] == 0.0f) {
        ++index;
    }
    return index;
}

/* The music from the loading thread must be the same as from memory, sample by sample. So
 * no part is late, missing or in the wrong place. */
static void test_music_has_no_gap(void) {
    const size_t count = (size_t)BLOCK_COUNT * BLOCK_FRAMES * CHANNEL_COUNT;
    float* streamed = SDL_calloc(count, sizeof(float));
    float* expected = SDL_calloc(count, sizeof(float));
    EXPECT(open_player());
    EXPECT(render_from_memory(expected));
    for (int block = 0; block < BLOCK_COUNT; ++block) {
        EXPECT(player_update(&sample, SDL_GetTicksNS(), 0.1f, 1280, 720));
        EXPECT(rkau_context_render(sample.audio,
                                   streamed + (size_t)block * BLOCK_FRAMES * CHANNEL_COUNT,
                                   BLOCK_FRAMES) == RKAU_OK);
        SDL_Delay(1);
    }
    /* The stream starts when its first parts are here, which can take some blocks. */
    const size_t streamed_start = find_sound(streamed, count);
    const size_t expected_start = find_sound(expected, count);
    const size_t compared = count - SDL_max(streamed_start, expected_start);
    /* At least one second after the loop. */
    EXPECT(compared > (size_t)33 * SAMPLE_RATE * CHANNEL_COUNT);
    size_t different = 0;
    for (size_t index = 0; index < compared; ++index) {
        if (fabsf(streamed[streamed_start + index] - expected[expected_start + index]) > 1e-6f) {
            ++different;
        }
    }
    printf("music: %d parts, %.2f seconds compared, %u different samples\n", (int)sample.parts,
           (double)compared / CHANNEL_COUNT / SAMPLE_RATE, (unsigned)different);
    EXPECT(different == 0);
    EXPECT(sample.late_parts == 0);
    EXPECT(sample.parts > 10);
    EXPECT(sample.problems == 0);
    EXPECT(player_destroy(&sample));
    SDL_free(streamed);
    SDL_free(expected);
}

int main(int argc, char** argv) {
    if (argc != 3) {
        printf("usage: screen_and_music_test PACK FOLDER\n");
        return 2;
    }
    folder = argv[2];
    char place[1024];
    get_loose_place(place, sizeof(place), "ui");
    EXPECT(SDL_CreateDirectory(place));
    /* Loose files from an earlier run that stopped in the middle. */
    get_loose_place(place, sizeof(place), "ui/player.css");
    SDL_RemovePath(place);
    get_loose_place(place, sizeof(place), "ui/player.html");
    SDL_RemovePath(place);
    get_loose_place(place, sizeof(place), "player.rkpk");
    EXPECT(SDL_CopyFile(argv[1], place));

    test_screen_from_the_pack();
    test_loose_files();
    test_broken_loose_file_keeps_the_screen();
    test_locked_loose_file();
    test_music_has_no_gap();
    if (failures == 0) {
        printf("all tests passed\n");
    } else {
        printf("%d checks failed\n", failures);
    }
    SDL_Quit();
    return failures == 0 ? 0 : 1;
}
