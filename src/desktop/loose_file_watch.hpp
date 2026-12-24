#pragma once

#include "desktop/file_system.hpp"
#include "desktop/watch_list.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <array>
#include <chrono>
#include <cstddef>
#include <mutex>
#include <string_view>

namespace rakit::pack::desktop {

// The state of the file at `place`, as the desktop file functions see it: a folder
// is no file.
[[nodiscard]] FileStamp stamp_loose_file(void* user_data, std::string_view place) noexcept;

// The core of rkpk_desktop_watch: the paths that games asked for, each with the
// places where the library looked for the file.
//
// The watch list keeps one text for each record. So a record is the path, a zero
// byte and the place: no path of the library has a zero byte.
class LooseFileWatch {
  public:
    // `stamp` gives the state of the file at a place.
    explicit LooseFileWatch(StampFunction stamp = &stamp_loose_file,
                            void* stamp_user_data = nullptr) noexcept;
    ~LooseFileWatch();
    LooseFileWatch(const LooseFileWatch&) = delete;
    LooseFileWatch& operator=(const LooseFileWatch&) = delete;
    LooseFileWatch(LooseFileWatch&&) = delete;
    LooseFileWatch& operator=(LooseFileWatch&&) = delete;

    // The callback that makes the records.
    [[nodiscard]] rkpk_lookup lookup() noexcept;

    // Does the work of rkpk_desktop_watch_poll() at the time `now`.
    [[nodiscard]] rkpk_result poll(std::chrono::steady_clock::time_point now,
                                   rkpk_desktop_changed_callback callback,
                                   void* user_data) noexcept;

  private:
    static void record(void* user_data, const char* path, std::size_t path_length,
                       const char* place, std::size_t place_length) noexcept;
    static FileStamp stamp_record(void* user_data, std::string_view record) noexcept;
    static bool collect(void* user_data, std::string_view record) noexcept;

    // Puts a path and a place into the watch list. Gives false when there is no
    // memory.
    [[nodiscard]] bool add(std::string_view path, std::string_view place) noexcept;
    // Makes room for `count` changed paths.
    [[nodiscard]] bool reserve_changed(std::size_t count) noexcept;

    StampFunction stamp_;
    void* stamp_user_data_;

    // Protects all members below.
    std::mutex mutex_;
    WatchList list_;
    // The text of the record that add() looks for. It is here and not on the stack,
    // because a search already has a place of this size there.
    std::array<char, std::size_t{RKPK_MAX_PATH_LENGTH} + 1 + 1 + RKPK_MAX_PLACE_LENGTH + 1 +
                         RKPK_MAX_PATH_LENGTH>
        record_{};
    // The paths that the running poll gives to the game, from the C heap. There is
    // room for all records, so a poll needs no memory. The texts are the ones of the
    // watch list, which keeps each text at its address until its end.
    std::string_view* changed_ = nullptr;
    std::size_t changed_count_ = 0;
    std::size_t changed_capacity_ = 0;
    bool is_polling_ = false;
    // A lookup since the last poll has no record.
    bool lost_lookup_ = false;
};

} // namespace rakit::pack::desktop
