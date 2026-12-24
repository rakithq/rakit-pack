#include "desktop/loose_file_watch.hpp"

#include "desktop/file_system.hpp"
#include "desktop/native_path.hpp"
#include "desktop/watch_list.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdlib>
#include <mutex>
#include <span>
#include <string_view>
#include <utility>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#else
#include <sys/stat.h>
#endif

namespace rakit::pack::desktop {
namespace {

// Between the path and the place of a record.
constexpr char separator = '\0';

bool is_folder(std::string_view place) noexcept {
    const NativePath name(place);
    if (name.get() == nullptr) {
        return false;
    }
#ifdef _WIN32
    const DWORD attributes = GetFileAttributesW(name.get());
    return attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat status{};
    return stat(name.get(), &status) == 0 && S_ISDIR(status.st_mode);
#endif
}

} // namespace

FileStamp stamp_loose_file(void* /*user_data*/, std::string_view place) noexcept {
    const FileStamp stamp = stamp_file(place);
    // A folder has a new time of change for each new file in it. Most places have no
    // file, so the second question to the operating system is rare.
    return stamp.exists && is_folder(place) ? FileStamp() : stamp;
}

LooseFileWatch::LooseFileWatch(StampFunction stamp, void* stamp_user_data) noexcept
    : stamp_(stamp), stamp_user_data_(stamp_user_data), list_(&LooseFileWatch::stamp_record, this) {
}

LooseFileWatch::~LooseFileWatch() {
    std::free(changed_);
}

rkpk_lookup LooseFileWatch::lookup() noexcept {
    return rkpk_lookup{.user_data = this, .callback = &LooseFileWatch::record};
}

void LooseFileWatch::record(void* user_data, const char* path, std::size_t path_length,
                            const char* place, std::size_t place_length) noexcept {
    auto& self = *static_cast<LooseFileWatch*>(user_data);
    const std::scoped_lock lock(self.mutex_);
    // The library takes no error from its lookup callback, so the next poll gives it.
    if (!self.add({path, path_length}, {place, place_length})) {
        self.lost_lookup_ = true;
    }
}

bool LooseFileWatch::add(std::string_view path, std::string_view place) noexcept {
    // Before the record: a poll must have room for all records.
    if (path.size() + 1 + place.size() > record_.size() || !reserve_changed(list_.size() + 1)) {
        return false;
    }
    char* end = std::ranges::copy(path, record_.data()).out;
    *end = separator;
    ++end;
    const std::span<char> native_place(end, place.size());
    std::ranges::copy(place, native_place.begin());
#ifdef _WIN32
    // Windows takes only `\` in a place with this prefix, and the desktop file
    // functions open it that way.
    if (place.starts_with(R"(\\?\)")) {
        std::ranges::replace(native_place, '/', '\\');
    }
#endif
    return list_.record({record_.data(), path.size() + 1 + place.size()}).has_value();
}

bool LooseFileWatch::reserve_changed(std::size_t count) noexcept {
    if (count <= changed_capacity_) {
        return true;
    }
    constexpr std::size_t first_capacity = 8;
    const std::size_t capacity = std::max(first_capacity, changed_capacity_ * 2);
    void* larger = std::realloc(changed_, capacity * sizeof(std::string_view));
    if (larger == nullptr) {
        return false;
    }
    changed_ = static_cast<std::string_view*>(larger);
    changed_capacity_ = capacity;
    return true;
}

FileStamp LooseFileWatch::stamp_record(void* user_data, std::string_view record) noexcept {
    const auto& self = *static_cast<const LooseFileWatch*>(user_data);
    return self.stamp_(self.stamp_user_data_, record.substr(record.find(separator) + 1));
}

bool LooseFileWatch::collect(void* user_data, std::string_view record) noexcept {
    auto& self = *static_cast<LooseFileWatch*>(user_data);
    const std::string_view path = record.substr(0, record.find(separator));
    // More than one place of the path can have a change.
    if (!std::ranges::contains(std::span(self.changed_, self.changed_count_), path)) {
        self.changed_[self.changed_count_] = path;
        ++self.changed_count_;
    }
    return true;
}

rkpk_result LooseFileWatch::poll(std::chrono::steady_clock::time_point now,
                                 rkpk_desktop_changed_callback callback, void* user_data) noexcept {
    {
        const std::scoped_lock lock(mutex_);
        if (is_polling_) {
            return RKPK_OK;
        }
        is_polling_ = true;
        changed_count_ = 0;
        list_.poll(now, &LooseFileWatch::collect, this);
    }
    for (std::size_t index = 0;; ++index) {
        std::string_view path;
        {
            // A load on another thread, or in the callback, can move the array.
            const std::scoped_lock lock(mutex_);
            if (index == changed_count_) {
                is_polling_ = false;
                return std::exchange(lost_lookup_, false) ? RKPK_ERROR_OUT_OF_MEMORY : RKPK_OK;
            }
            path = changed_[index];
        }
        // With no lock, so that the game can load files here.
        callback(user_data, path.data(), path.size());
    }
}

} // namespace rakit::pack::desktop
