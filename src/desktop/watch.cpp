#include "desktop/loose_file_watch.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <chrono>
#include <cstdlib>
#include <memory>
#include <new> // IWYU pragma: keep (placement new)

struct rkpk_desktop_watch {
    rakit::pack::desktop::LooseFileWatch files;
};

extern "C" rkpk_result rkpk_desktop_watch_create(rkpk_desktop_watch** out_watch) {
    if (out_watch == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    // From the C heap, as all memory of the desktop part: a game can replace the
    // global operator new.
    void* memory = std::malloc(sizeof(rkpk_desktop_watch));
    *out_watch = memory != nullptr ? ::new (memory) rkpk_desktop_watch : nullptr;
    return memory != nullptr ? RKPK_OK : RKPK_ERROR_OUT_OF_MEMORY;
}

// NOLINTNEXTLINE(misc-const-correctness): the public header gives the type of the handle.
extern "C" rkpk_result rkpk_desktop_watch_destroy(rkpk_desktop_watch* watch) {
    if (watch != nullptr) {
        std::destroy_at(watch);
        std::free(watch);
    }
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_desktop_watch_get_lookup(rkpk_desktop_watch* watch,
                                                     rkpk_lookup* out_lookup) {
    if (out_lookup == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_lookup = rkpk_lookup{};
    if (watch == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_lookup = watch->files.lookup();
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_desktop_watch_poll(rkpk_desktop_watch* watch,
                                               rkpk_desktop_changed_callback callback,
                                               void* user_data) {
    if (watch == nullptr || callback == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    return watch->files.poll(std::chrono::steady_clock::now(), callback, user_data);
}
