#include "desktop/native_path.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <expected>
#include <limits>
#include <string_view>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <array>
#include <atomic>
#include <bit>
#include <cstdlib>
#include <new>
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

#include <cerrno>
#endif

namespace {

using rakit::pack::desktop::FileError;
using rakit::pack::desktop::NativePath;

// The largest size of a file that the operating systems know. No file has
// bytes after it, and a read past it is an error there.
constexpr std::uint64_t max_position = std::numeric_limits<std::int64_t>::max();

// The largest read of one call to the operating system.
#ifdef _WIN32
// Windows sends all of a large read to the disk at once, and a small read of
// another thread then waits behind it, also with a handle of its own.
constexpr std::size_t max_read_size = std::size_t{1} << 20U;
#else
// macOS refuses a size above 2 GiB.
constexpr std::size_t max_read_size = std::size_t{1} << 30U;
#endif

// An open file, in the form that the library keeps it, and its size.
struct NativeFile {
    void* handle;
    std::uint64_t size;
};

#ifdef _WIN32

constexpr DWORD share_all = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;

// An open file. Windows does the reads of one handle one after the other, so
// reads at the same time need more than one handle.
struct OpenFile {
    // Bit N is set while a read has handles[N].
    std::atomic<std::uint32_t> taken;
    // The first handle is there from the open to the close. A read makes one of
    // the others when it takes it for the first time.
    std::array<HANDLE, std::numeric_limits<std::uint32_t>::digits> handles;
    // Which file the first handle has. A read cannot ask for it: the question
    // waits for the reads of that handle.
    std::expected<FILE_ID_INFO, rkpk_result> id;
};

std::expected<FILE_ID_INFO, rkpk_result> file_id(HANDLE handle) noexcept {
    FILE_ID_INFO info{};
    if (GetFileInformationByHandleEx(handle, FileIdInfo, &info, sizeof(info)) == 0) {
        return std::unexpected(RKPK_ERROR_FILE_READ);
    }
    return info;
}

// Makes one more handle for an open file.
std::expected<HANDLE, rkpk_result> open_again(const OpenFile& file) noexcept {
    HANDLE next = ReOpenFile(file.handles.front(), GENERIC_READ, share_all, 0);
    if (next == INVALID_HANDLE_VALUE) {
        return std::unexpected(RKPK_ERROR_FILE_READ);
    }
    // On a network drive, Windows opens the path again, and another program can
    // have put a new file there. The bytes of two files must not mix.
    const std::expected<FILE_ID_INFO, rkpk_result> next_id = file_id(next);
    if (!file.id || !next_id || std::memcmp(&*file.id, &*next_id, sizeof(FILE_ID_INFO)) != 0) {
        CloseHandle(next);
        return std::unexpected(RKPK_ERROR_FILE_READ);
    }
    return next;
}

// A handle of an open file for one read. No other read has it, except when
// there is no free one or Windows gives no more: then reads share the first
// handle, and wait for each other.
class ReadHandle {
  public:
    explicit ReadHandle(OpenFile& file) noexcept : file_(file), bit_(take_free(file.taken)) {
        if (bit_ == 0) {
            return;
        }
        HANDLE& handle = file.handles.at(static_cast<std::size_t>(std::countr_zero(bit_)));
        if (handle == nullptr) {
            const std::expected<HANDLE, rkpk_result> next = open_again(file);
            if (!next) {
                // Not an error for the game: the read shares the first handle.
                return;
            }
            handle = *next;
        }
        handle_ = handle;
    }
    ~ReadHandle() { file_.taken.fetch_and(~bit_, std::memory_order_release); }
    ReadHandle(const ReadHandle&) = delete;
    ReadHandle& operator=(const ReadHandle&) = delete;
    ReadHandle(ReadHandle&&) = delete;
    ReadHandle& operator=(ReadHandle&&) = delete;

    [[nodiscard]] HANDLE get() const noexcept { return handle_; }

  private:
    // Sets the lowest bit that is not set, and gives it, or 0 when all are set.
    // One thread thus always has the same handle: Windows reads ahead for each
    // handle.
    static std::uint32_t take_free(std::atomic<std::uint32_t>& taken) noexcept {
        std::uint32_t before = taken.load(std::memory_order_relaxed);
        while (true) {
            const std::uint32_t free = ~before & (before + 1);
            if (free == 0 ||
                taken.compare_exchange_weak(before, before | free, std::memory_order_acquire,
                                            std::memory_order_relaxed)) {
                return free;
            }
        }
    }

    OpenFile& file_;
    HANDLE handle_ = file_.handles.front();
    // The bit of this read in OpenFile::taken, or 0.
    std::uint32_t bit_;
};

// The result for the error of a failed open.
rkpk_result open_error(const NativePath& name) noexcept {
    switch (GetLastError()) {
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    // Windows cannot have a file with this name, so it is not there.
    case ERROR_INVALID_NAME:
    case ERROR_BAD_PATHNAME:
    case ERROR_FILENAME_EXCED_RANGE:
    // The server or its shared folder is not there.
    case ERROR_BAD_NETPATH:
    case ERROR_BAD_NET_NAME:
        return RKPK_ERROR_NOT_FOUND;
    case ERROR_NOT_ENOUGH_MEMORY:
    case ERROR_OUTOFMEMORY:
        return RKPK_ERROR_OUT_OF_MEMORY;
    case ERROR_ACCESS_DENIED: {
        // An open of a folder gives this error too.
        const DWORD attributes = GetFileAttributesW(name.get());
        const bool is_folder =
            attributes != INVALID_FILE_ATTRIBUTES && (attributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        return is_folder ? RKPK_ERROR_NOT_FOUND : RKPK_ERROR_FILE_READ;
    }
    default:
        return RKPK_ERROR_FILE_READ;
    }
}

std::expected<NativeFile, rkpk_result> open_native(const NativePath& name) noexcept {
    // The share modes let an editor or a build save the file while the game
    // has it open.
    HANDLE handle = CreateFileW(name.get(), GENERIC_READ, share_all, nullptr, OPEN_EXISTING,
                                FILE_ATTRIBUTE_NORMAL, nullptr);
    if (handle == INVALID_HANDLE_VALUE) {
        return std::unexpected(open_error(name));
    }
    // Some names are devices in each folder, for example "nul". No file can have
    // such a name, so it is not there.
    if (GetFileType(handle) != FILE_TYPE_DISK) {
        CloseHandle(handle);
        return std::unexpected(RKPK_ERROR_NOT_FOUND);
    }
    LARGE_INTEGER size{};
    if (GetFileSizeEx(handle, &size) == 0) {
        CloseHandle(handle);
        return std::unexpected(RKPK_ERROR_FILE_READ);
    }
    void* memory = std::malloc(sizeof(OpenFile));
    if (memory == nullptr) {
        CloseHandle(handle);
        return std::unexpected(RKPK_ERROR_OUT_OF_MEMORY);
    }
    auto* file = new (memory) OpenFile{};
    file->handles.front() = handle;
    file->id = file_id(handle);
    return NativeFile{.handle = file, .size = static_cast<std::uint64_t>(size.QuadPart)};
}

// Reads up to `size` bytes at `position`, and gives the number of bytes, which
// is 0 at the end of the file.
std::expected<std::size_t, rkpk_result> read_native(void* file, std::uint64_t position,
                                                    void* buffer, std::size_t size) noexcept {
    const ReadHandle handle(*static_cast<OpenFile*>(file));
    // With an OVERLAPPED, a read has its own position, so that threads can
    // share a handle.
    OVERLAPPED at{};
    at.Offset = static_cast<DWORD>(position & 0xFFFFFFFFU);
    at.OffsetHigh = static_cast<DWORD>(position >> 32U);
    DWORD count = 0;
    if (ReadFile(handle.get(), buffer, static_cast<DWORD>(size), &count, &at) == 0 &&
        GetLastError() != ERROR_HANDLE_EOF) {
        return std::unexpected(RKPK_ERROR_FILE_READ);
    }
    return count;
}

void close_native(void* handle) noexcept {
    auto* file = static_cast<OpenFile*>(handle);
    for (HANDLE each : file->handles) {
        if (each != nullptr) {
            CloseHandle(each);
        }
    }
    std::free(file);
}

#else

// The library keeps an open file as a pointer, so the number of the file is in
// the pointer value. This needs no memory for an open file.
void* to_handle(int file) noexcept {
    // NOLINTNEXTLINE(performance-no-int-to-ptr): nothing reads memory through this pointer.
    return reinterpret_cast<void*>(static_cast<std::intptr_t>(file));
}

int from_handle(const void* handle) noexcept {
    return static_cast<int>(reinterpret_cast<std::intptr_t>(handle));
}

// The result for the error of a failed open.
rkpk_result open_error(const NativePath& name) noexcept {
    switch (errno) {
    case ENOENT:
    // A file is in the place of a folder.
    case ENOTDIR:
    // The system cannot have a file with this name, so it is not there. EINVAL
    // and EILSEQ come from file systems that refuse some characters.
    case ENAMETOOLONG:
    case EINVAL:
    case EILSEQ:
        return RKPK_ERROR_NOT_FOUND;
    case ENOMEM:
        return RKPK_ERROR_OUT_OF_MEMORY;
    case EACCES: {
        // An open of a folder with no read permission gives this error too.
        struct stat status{};
        const bool is_folder = stat(name.get(), &status) == 0 && S_ISDIR(status.st_mode);
        return is_folder ? RKPK_ERROR_NOT_FOUND : RKPK_ERROR_FILE_READ;
    }
    default:
        return RKPK_ERROR_FILE_READ;
    }
}

// Opens a file for reads, or gives -1 and sets errno. A signal can stop an
// open, so try again then.
int open_descriptor(const char* name) noexcept {
    while (true) {
        // With O_NONBLOCK, the open of a pipe does not wait for a writer.
        // NOLINTNEXTLINE(cppcoreguidelines-pro-type-vararg): open() has no other form.
        const int file = open(name, O_RDONLY | O_CLOEXEC | O_NONBLOCK);
        if (file >= 0 || errno != EINTR) {
            return file;
        }
    }
}

std::expected<NativeFile, rkpk_result> open_native(const NativePath& name) noexcept {
    const int file = open_descriptor(name.get());
    if (file < 0) {
        return std::unexpected(open_error(name));
    }
    struct stat status{};
    static_assert(sizeof(status.st_size) == sizeof(std::int64_t),
                  "files need 64-bit positions: build with _FILE_OFFSET_BITS=64");
    if (fstat(file, &status) != 0 || !S_ISREG(status.st_mode)) {
        const bool is_folder = S_ISDIR(status.st_mode);
        close(file);
        return std::unexpected(is_folder ? RKPK_ERROR_NOT_FOUND : RKPK_ERROR_FILE_READ);
    }
    return NativeFile{
        .handle = to_handle(file),
        .size = static_cast<std::uint64_t>(status.st_size),
    };
}

// Reads up to `size` bytes at `position`, and gives the number of bytes, which
// is 0 at the end of the file.
std::expected<std::size_t, rkpk_result> read_native(const void* handle, std::uint64_t position,
                                                    void* buffer, std::size_t size) noexcept {
    while (true) {
        const auto count =
            pread(from_handle(handle), buffer, size, static_cast<std::int64_t>(position));
        if (count >= 0) {
            return static_cast<std::size_t>(count);
        }
        // A signal can stop a read, so try again then.
        if (errno != EINTR) {
            return std::unexpected(RKPK_ERROR_FILE_READ);
        }
    }
}

void close_native(const void* handle) noexcept {
    close(from_handle(handle));
}

#endif

std::expected<NativeFile, rkpk_result> open_place(std::string_view place) noexcept {
    const NativePath name(place);
    if (name.get() == nullptr) {
        return std::unexpected(name.error() == FileError::out_of_memory ? RKPK_ERROR_OUT_OF_MEMORY
                                                                        : RKPK_ERROR_FILE_READ);
    }
    return open_native(name);
}

#ifdef _WIN32

// Opens a place that starts with the prefix `\\?\`. Windows then takes only
// `\` between the folders, but a path of the library has `/`.
std::expected<NativeFile, rkpk_result> open_prefixed_place(std::string_view place) noexcept {
    auto* copy = static_cast<char*>(std::malloc(place.size()));
    if (copy == nullptr) {
        return std::unexpected(RKPK_ERROR_OUT_OF_MEMORY);
    }
    std::ranges::replace_copy(place, copy, '/', '\\');
    const std::expected<NativeFile, rkpk_result> file =
        open_place(std::string_view(copy, place.size()));
    std::free(copy);
    return file;
}

#endif

rkpk_result open_file(void* /*user_data*/, const char* place, std::size_t place_length,
                      void** out_file, std::uint64_t* out_size) noexcept {
    const std::string_view text(place, place_length);
#ifdef _WIN32
    const std::expected<NativeFile, rkpk_result> file =
        text.starts_with(R"(\\?\)") ? open_prefixed_place(text) : open_place(text);
#else
    const std::expected<NativeFile, rkpk_result> file = open_place(text);
#endif
    if (!file) {
        return file.error();
    }
    *out_file = file->handle;
    *out_size = file->size;
    return RKPK_OK;
}

// NOLINTNEXTLINE(misc-const-correctness): the callback type gives the file with no const.
rkpk_result read_file(void* /*user_data*/, void* file, std::uint64_t position, void* buffer,
                      std::size_t size, std::size_t* out_size) noexcept {
    *out_size = 0;
    // One call can give fewer bytes than there are, so read until the end of
    // the buffer or of the file.
    std::size_t total = 0;
    while (total < size && position < max_position) {
        const auto part_size =
            std::min<std::uint64_t>({size - total, max_read_size, max_position - position});
        const std::expected<std::size_t, rkpk_result> count =
            read_native(file, position, static_cast<unsigned char*>(buffer) + total,
                        static_cast<std::size_t>(part_size));
        if (!count) {
            return count.error();
        }
        if (*count == 0) {
            break;
        }
        total += *count;
        position += *count;
    }
    *out_size = total;
    return RKPK_OK;
}

// NOLINTNEXTLINE(misc-const-correctness): the callback type gives the file with no const.
void close_file(void* /*user_data*/, void* file) noexcept {
    close_native(file);
}

} // namespace

extern "C" rkpk_result rkpk_desktop_files_get_functions(rkpk_file_functions* out_functions) {
    if (out_functions == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    // There is one version of the struct, so there is one correct size.
    const std::uint32_t struct_size = out_functions->struct_size;
    if (struct_size != sizeof(rkpk_file_functions)) {
        // Write only the fields that the struct of the host has.
        const std::size_t covered = std::min<std::size_t>(struct_size, sizeof(rkpk_file_functions));
        if (covered > sizeof(struct_size)) {
            std::memset(reinterpret_cast<unsigned char*>(out_functions) + sizeof(struct_size), 0,
                        covered - sizeof(struct_size));
        }
        return RKPK_ERROR_INVALID_STRUCT_SIZE;
    }
    *out_functions = rkpk_file_functions{
        .struct_size = struct_size,
        .user_data = nullptr,
        .open = &open_file,
        .read = &read_file,
        .close = &close_file,
    };
    return RKPK_OK;
}
