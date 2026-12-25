#include "temporary_file.hpp"

#include <cerrno>
#include <cstdio>
#include <expected>
#include <filesystem>
#include <span>
#include <string>
#include <system_error>
#include <utility>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

namespace rakit::pack::tool {
namespace {

std::unexpected<std::error_code> last_error() {
    return std::unexpected(std::error_code(errno, std::generic_category()));
}

// Makes a new file for writes. Gives null and sets errno when it cannot, also
// when the file is there.
std::FILE* open_new(const std::filesystem::path& path) {
#ifdef _WIN32
    std::FILE* file = nullptr;
    const errno_t error = _wfopen_s(&file, path.c_str(), L"wbx");
    if (error != 0) {
        errno = error;
        return nullptr;
    }
    return file;
#else
    return std::fopen(path.c_str(), "wbx");
#endif
}

// Waits until the bytes of the file are on the disk. Without this, a power
// failure after the rename can leave an empty pack.
int sync(std::FILE* file) {
#ifdef _WIN32
    return _commit(_fileno(file));
#else
    // NOLINTNEXTLINE(misc-include-cleaner): POSIX adds fileno() to <stdio.h>.
    return fsync(fileno(file));
#endif
}

} // namespace

std::expected<TemporaryFile, std::error_code>
TemporaryFile::create(const std::filesystem::path& folder) {
    // Runs that were stopped, and runs at the same time, use some of the names.
    constexpr int max_names = 1000;
    for (int number = 0; number < max_names; ++number) {
        std::filesystem::path path = folder / (".rakit-pack-" + std::to_string(number) + ".tmp");
        if (std::FILE* file = open_new(path); file != nullptr) {
            return TemporaryFile(std::move(path), file);
        }
        if (errno != EEXIST) {
            break;
        }
    }
    return last_error();
}

std::expected<TemporaryFile, std::error_code>
TemporaryFile::create_at(const std::filesystem::path& path) {
    std::FILE* file = open_new(path);
    if (file == nullptr) {
        return last_error();
    }
    return TemporaryFile(path, file);
}

TemporaryFile::TemporaryFile(std::filesystem::path path, std::FILE* file)
    : path_(std::move(path)), file_(file) {}

TemporaryFile::TemporaryFile(TemporaryFile&& other) noexcept
    : path_(std::exchange(other.path_, {})), file_(std::exchange(other.file_, nullptr)) {}

TemporaryFile::~TemporaryFile() {
    if (file_ != nullptr) {
        // The file goes away, so an error changes nothing.
        static_cast<void>(std::fclose(file_));
    }
    if (!path_.empty()) {
        std::error_code ignored;
        std::filesystem::remove(path_, ignored);
    }
}

std::expected<void, std::error_code> TemporaryFile::append(std::span<const unsigned char> bytes) {
    if (std::fwrite(bytes.data(), 1, bytes.size(), file_) != bytes.size()) {
        return last_error();
    }
    return {};
}

std::expected<void, std::error_code>
TemporaryFile::replace_start(std::span<const unsigned char> bytes) {
    if (std::fseek(file_, 0, SEEK_SET) != 0) {
        return last_error();
    }
    return append(bytes);
}

std::expected<void, std::error_code> TemporaryFile::keep() {
    if (std::fclose(std::exchange(file_, nullptr)) != 0) {
        return last_error();
    }
    path_.clear();
    return {};
}

std::expected<void, std::error_code> TemporaryFile::close() {
    if (std::fflush(file_) != 0 || sync(file_) != 0) {
        return last_error();
    }
    if (std::fclose(std::exchange(file_, nullptr)) != 0) {
        return last_error();
    }
    return {};
}

std::expected<void, std::error_code> TemporaryFile::replace(const std::filesystem::path& path) {
    std::error_code error;
    std::filesystem::rename(path_, path, error);
    if (error) {
        return std::unexpected(error);
    }
    path_.clear();
    return {};
}

} // namespace rakit::pack::tool
