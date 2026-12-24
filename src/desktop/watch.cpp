#include "desktop/loose_file_watch.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <chrono>
#include <new>

struct rkpk_desktop_watch {
    rakit::pack::desktop::LooseFileWatch files;
};

extern "C" rkpk_result rkpk_desktop_watch_create(rkpk_desktop_watch** out_watch) {
    if (out_watch == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_watch = new (std::nothrow) rkpk_desktop_watch;
    return *out_watch != nullptr ? RKPK_OK : RKPK_ERROR_OUT_OF_MEMORY;
}

// NOLINTNEXTLINE(misc-const-correctness): the public header gives the type of the handle.
extern "C" rkpk_result rkpk_desktop_watch_destroy(rkpk_desktop_watch* watch) {
    delete watch;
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
