#include "desktop/folder_walk.hpp"

#include "desktop/native_path.hpp"
#include "desktop/system_result.hpp"
#include "rakit_pack.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <expected>
#include <span>
#include <string_view>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#else
#include <dirent.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#include <cerrno>
#include <climits> // IWYU pragma: keep (PATH_MAX)
#endif

namespace rakit::pack::desktop {
namespace {

// A text in memory from the C heap.
class HeapText {
  public:
    HeapText() noexcept = default;
    ~HeapText() { std::free(text_); }
    HeapText(const HeapText&) = delete;
    HeapText& operator=(const HeapText&) = delete;
    HeapText(HeapText&&) = delete;
    HeapText& operator=(HeapText&&) = delete;

    // Adds `text`, which is not a part of this text, at the end.
    [[nodiscard]] std::expected<void, rkpk_result> append(std::string_view text) noexcept {
        if (text.size() > capacity_ - size_) {
            const std::size_t capacity = std::max(size_ + text.size(), capacity_ * 2);
            void* larger = std::realloc(text_, capacity);
            if (larger == nullptr) {
                return std::unexpected(RKPK_ERROR_OUT_OF_MEMORY);
            }
            text_ = static_cast<char*>(larger);
            capacity_ = capacity;
        }
        std::ranges::copy(text, text_ + size_);
        size_ += text.size();
        return {};
    }

    // Keeps only the first `size` bytes. There are at least that many.
    void shrink(std::size_t size) noexcept { size_ = size; }

    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] std::string_view view() const noexcept { return {text_, size_}; }
    [[nodiscard]] std::span<char> bytes() noexcept { return {text_, size_}; }

  private:
    char* text_ = nullptr;
    std::size_t size_ = 0;
    std::size_t capacity_ = 0;
};

// The end of a step of the walk. An error ends all of the walk with this result,
// which is RKPK_OK when the callback stops it.
using Step = std::expected<void, rkpk_result>;

// What an entry of a folder is for the walk.
enum class EntryKind : std::uint8_t {
    // A file, or a link to a file.
    file,
    // A folder, but not a link to one.
    folder,
    // An entry that the walk leaves out: a link to a folder, a broken link, a pipe
    // or a device.
    other,
};

class FolderWalk {
  public:
    FolderWalk(rkpk_list_callback callback, void* callback_data) noexcept
        : callback_(callback), callback_data_(callback_data) {}

    // The walk keeps its own list of folders: a function that calls itself could
    // use all of the stack.
    [[nodiscard]] Step run(std::string_view place) noexcept {
        if (const Step added = place_.append(place); !added) {
            return added;
        }
        // The place of a file has the same "/" at an open.
        if (!place.empty() && !place.ends_with('/') && !place.ends_with('\\')) {
            if (const Step added = place_.append("/"); !added) {
                return added;
            }
        }
        root_size_ = place_.size();
#ifdef _WIN32
        if (const Step measured = measure_root(); !measured) {
            return measured;
        }
#endif
        if (const Step read = read_folder(); !read) {
            return read;
        }
        while (pending_.size() > 0) {
            if (const Step taken = take_pending(); !taken) {
                return taken;
            }
            // Another program can delete a folder at any time, so a subfolder that
            // is not there now is no error.
            if (const Step read = read_folder(); !read && read.error() != RKPK_ERROR_NOT_FOUND) {
                return read;
            }
        }
        return {};
    }

  private:
    // Gives the files of the folder at `place_` to the callback, and puts its
    // subfolders on the list.
    [[nodiscard]] Step read_folder() noexcept;

    [[nodiscard]] Step add_file(std::string_view name) noexcept {
        const std::size_t folder_size = place_.size();
        if (const Step added = place_.append(name); !added) {
            return added;
        }
        const std::string_view path = place_.view().substr(root_size_);
        const rkpk_list_action action = callback_(callback_data_, path.data(), path.size());
        place_.shrink(folder_size);
        if (action != RKPK_LIST_CONTINUE) {
            return std::unexpected(RKPK_OK);
        }
        return {};
    }

    [[nodiscard]] Step add_folder(std::string_view name) noexcept {
        const std::string_view path = place_.view().substr(root_size_);
        // The path of a file in it has a "/" and at least one byte more. No load
        // takes a longer path.
        if (path.size() + name.size() + 2 > RKPK_MAX_PATH_LENGTH) {
            return {};
        }
        for (const std::string_view part : {path, name, std::string_view("/\0", 2)}) {
            if (const Step added = pending_.append(part); !added) {
                return added;
            }
        }
        return {};
    }

    // Takes the last folder of the list, and makes `place_` its place.
    [[nodiscard]] Step take_pending() noexcept {
        pending_.shrink(pending_.size() - 1);
        const std::size_t start = pending_.view().rfind('\0') + 1;
        place_.shrink(root_size_);
        const Step added = place_.append(pending_.view().substr(start));
        pending_.shrink(start);
        return added;
    }

#ifdef _WIN32
    [[nodiscard]] Step add_entry(std::string_view name, const WIN32_FIND_DATAW& entry) noexcept;
    // Puts the native form of `place_` with `name` after it into `native_`.
    [[nodiscard]] Step set_native(std::string_view name) noexcept;
    // Finds `full_root_size_`.
    [[nodiscard]] Step measure_root() noexcept;

    HeapText native_;
    // The size of the place of the listed folder with the working folder before it.
    // Windows has its limit for this size.
    std::size_t full_root_size_ = 0;
#endif
    rkpk_list_callback callback_;
    void* callback_data_;
    // The place of the folder that the walk reads now, with a "/" at its end. It
    // is empty for the working folder.
    HeapText place_;
    // The size of the place of the listed folder. The path of a file comes after
    // it.
    std::size_t root_size_ = 0;
    // The paths of the folders that the walk did not read yet, each with a "/" and
    // a zero byte at its end.
    HeapText pending_;
};

#ifdef _WIN32

// The search for the entries of a folder, closed at the end of a scope.
class FolderSearch {
  public:
    explicit FolderSearch(const NativePath& pattern) noexcept
        : search_(FindFirstFileExW(pattern.get(), FindExInfoBasic, &entry_, FindExSearchNameMatch,
                                   nullptr, FIND_FIRST_EX_LARGE_FETCH)) {}
    ~FolderSearch() {
        if (is_open()) {
            FindClose(search_);
        }
    }
    FolderSearch(const FolderSearch&) = delete;
    FolderSearch& operator=(const FolderSearch&) = delete;
    FolderSearch(FolderSearch&&) = delete;
    FolderSearch& operator=(FolderSearch&&) = delete;

    [[nodiscard]] bool is_open() const noexcept { return search_ != INVALID_HANDLE_VALUE; }
    // An open search has a first entry.
    [[nodiscard]] const WIN32_FIND_DATAW& entry() const noexcept { return entry_; }
    // Goes to the next entry. Gives false at the end and after an error.
    [[nodiscard]] bool next() noexcept { return FindNextFileW(search_, &entry_) != 0; }

  private:
    // Before the search, which writes into it.
    WIN32_FIND_DATAW entry_{};
    HANDLE search_;
};

// Finds out if the link at `name` leads to a file.
std::expected<EntryKind, rkpk_result> kind_behind_link(const NativePath& name) noexcept {
    // The open follows the link. With FILE_FLAG_BACKUP_SEMANTICS, a folder opens
    // too.
    HANDLE target = CreateFileW(name.get(), FILE_READ_ATTRIBUTES,
                                FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr);
    if (target == INVALID_HANDLE_VALUE) {
        // A link that leads to itself has an error of its own, and so has a link
        // that only another system can follow, for example one from the Linux
        // subsystem. An open does not find a file there.
        const DWORD error = GetLastError();
        const bool is_broken = error == ERROR_CANT_RESOLVE_FILENAME ||
                               error == ERROR_CANT_ACCESS_FILE ||
                               last_error_result() == RKPK_ERROR_NOT_FOUND;
        if (is_broken) {
            return EntryKind::other;
        }
        return std::unexpected(last_error_result());
    }
    BY_HANDLE_FILE_INFORMATION information{};
    const bool is_file = GetFileType(target) == FILE_TYPE_DISK &&
                         GetFileInformationByHandle(target, &information) != 0 &&
                         (information.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0;
    CloseHandle(target);
    return is_file ? EntryKind::file : EntryKind::other;
}

// The text for the functions of Windows. After the prefix `\\?\`, Windows takes
// only `\` between the folders, but a path of the library has `/`.
Step FolderWalk::set_native(std::string_view name) noexcept {
    native_.shrink(0);
    for (const std::string_view part : {place_.view(), name}) {
        if (const Step added = native_.append(part); !added) {
            return added;
        }
    }
    if (native_.view().starts_with(R"(\\?\)")) {
        std::ranges::replace(native_.bytes(), '/', '\\');
    }
    return {};
}

Step FolderWalk::measure_root() noexcept {
    if (const Step set = set_native(place_.size() == 0 ? "." : ""); !set) {
        return set;
    }
    const NativePath root(native_.view());
    if (root.get() == nullptr) {
        return std::unexpected(name_error_result(root));
    }
    // With no buffer, the function gives the size that it needs. It gives 0 after
    // an error, and the text itself is then the best answer.
    const std::size_t size = GetFullPathNameW(root.get(), 0, nullptr, nullptr);
    full_root_size_ = std::max(size, root_size_);
    return {};
}

Step FolderWalk::add_entry(std::string_view name, const WIN32_FIND_DATAW& entry) noexcept {
    const bool is_folder = (entry.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
    // A symbolic link and a junction have another name behind them. Other files
    // with a reparse point, for example the ones of a cloud drive, are no links.
    const bool is_link = (entry.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) != 0 &&
                         IsReparseTagNameSurrogate(entry.dwReserved0);
    if (is_folder) {
        return is_link ? Step() : add_folder(name);
    }
    // Without the prefix, Windows can refuse a long place at an open. It depends on
    // the settings of the program and of the system, so ask Windows.
    const bool is_long = full_root_size_ + (place_.size() - root_size_) + name.size() >= MAX_PATH;
    if (!is_link && !is_long) {
        return add_file(name);
    }
    if (const Step set = set_native(name); !set) {
        return set;
    }
    const NativePath native(native_.view());
    if (native.get() == nullptr) {
        return std::unexpected(name_error_result(native));
    }
    if (is_link) {
        const std::expected<EntryKind, rkpk_result> kind = kind_behind_link(native);
        if (!kind) {
            return std::unexpected(kind.error());
        }
        return *kind == EntryKind::file ? add_file(name) : Step();
    }
    return GetFileAttributesW(native.get()) != INVALID_FILE_ATTRIBUTES ? add_file(name) : Step();
}

Step FolderWalk::read_folder() noexcept {
    if (const Step set = set_native("*"); !set) {
        return set;
    }
    const NativePath pattern(native_.view());
    if (pattern.get() == nullptr) {
        return std::unexpected(name_error_result(pattern));
    }
    FolderSearch search(pattern);
    if (!search.is_open()) {
        return std::unexpected(last_error_result());
    }
    // UTF-8 has at most 3 bytes for each unit of UTF-16.
    std::array<char, std::size_t{MAX_PATH} * 3> buffer{};
    do {
        const WIN32_FIND_DATAW& entry = search.entry();
        const int size =
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, &entry.cFileName[0], -1,
                                buffer.data(), static_cast<int>(buffer.size()), nullptr, nullptr);
        // A name with half a surrogate pair has no UTF-8 form, so no path can name
        // the file.
        if (size == 0) {
            continue;
        }
        const std::string_view name = buffer.data();
        if (name == "." || name == "..") {
            continue;
        }
        if (const Step added = add_entry(name, entry); !added) {
            return added;
        }
    } while (search.next());
    if (GetLastError() != ERROR_NO_MORE_FILES) {
        return std::unexpected(RKPK_ERROR_FILE_READ);
    }
    return {};
}

#else

// Opens a folder, or gives null and sets errno. A signal can stop an open, so try
// again then.
DIR* open_folder(const char* name) noexcept {
    while (true) {
        DIR* folder = opendir(name);
        if (folder != nullptr || errno != EINTR) {
            return folder;
        }
    }
}

// An open folder, closed at the end of a scope.
class OpenFolder {
  public:
    explicit OpenFolder(const char* name) noexcept : folder_(open_folder(name)) {}
    ~OpenFolder() {
        if (folder_ != nullptr) {
            closedir(folder_);
        }
    }
    OpenFolder(const OpenFolder&) = delete;
    OpenFolder& operator=(const OpenFolder&) = delete;
    OpenFolder(OpenFolder&&) = delete;
    OpenFolder& operator=(OpenFolder&&) = delete;

    // Null when the folder did not open.
    [[nodiscard]] DIR* get() const noexcept { return folder_; }

  private:
    DIR* folder_;
};

// The system refuses a longer place at an open.
// NOLINTNEXTLINE(misc-include-cleaner): <climits> gives PATH_MAX on each system.
constexpr std::size_t max_native_length = PATH_MAX - 1;

// The mode of an entry, or 0 when the entry is not there. `flags` are the ones of
// fstatat().
std::expected<mode_t, rkpk_result> mode_of(DIR* folder, const char* name, int flags) noexcept {
    struct stat status{};
    if (fstatat(dirfd(folder), name, &status, flags) == 0) {
        return status.st_mode;
    }
    // A link that leads to itself has an error of its own.
    if (errno == ELOOP || last_error_result() == RKPK_ERROR_NOT_FOUND) {
        return mode_t{0};
    }
    return std::unexpected(last_error_result());
}

std::expected<EntryKind, rkpk_result> kind_of(DIR* folder, const dirent& entry) noexcept {
    const char* name = &entry.d_name[0];
    auto mode = static_cast<mode_t>(DTTOIF(entry.d_type));
    // Some file systems do not give the kind of an entry with its name.
    if (entry.d_type == DT_UNKNOWN) {
        const std::expected<mode_t, rkpk_result> own = mode_of(folder, name, AT_SYMLINK_NOFOLLOW);
        if (!own) {
            return std::unexpected(own.error());
        }
        mode = *own;
    }
    if (S_ISDIR(mode)) {
        return EntryKind::folder;
    }
    if (S_ISLNK(mode)) {
        const std::expected<mode_t, rkpk_result> target = mode_of(folder, name, 0);
        if (!target) {
            return std::unexpected(target.error());
        }
        mode = *target;
    }
    return S_ISREG(mode) ? EntryKind::file : EntryKind::other;
}

Step FolderWalk::read_folder() noexcept {
    const NativePath name(place_.size() == 0 ? "." : place_.view());
    if (name.get() == nullptr) {
        return std::unexpected(name_error_result(name));
    }
    const OpenFolder folder(name.get());
    if (folder.get() == nullptr) {
        return std::unexpected(last_error_result());
    }
    while (true) {
        // The end of the folder does not change errno, but an error does.
        errno = 0;
        const dirent* entry = readdir(folder.get());
        if (entry == nullptr) {
            break;
        }
        const std::string_view entry_name = &entry->d_name[0];
        if (entry_name == "." || entry_name == "..") {
            continue;
        }
        const std::expected<EntryKind, rkpk_result> kind = kind_of(folder.get(), *entry);
        if (!kind) {
            return std::unexpected(kind.error());
        }
        Step added;
        if (*kind == EntryKind::folder) {
            added = add_folder(entry_name);
        } else if (*kind == EntryKind::file &&
                   place_.size() + entry_name.size() <= max_native_length) {
            added = add_file(entry_name);
        }
        if (!added) {
            return added;
        }
    }
    return errno == 0 ? Step() : std::unexpected(last_error_result());
}

#endif

} // namespace

rkpk_result walk_folder(std::string_view place, rkpk_list_callback callback,
                        void* callback_data) noexcept {
    const Step walked = FolderWalk(callback, callback_data).run(place);
    return walked ? RKPK_OK : walked.error();
}

} // namespace rakit::pack::desktop
