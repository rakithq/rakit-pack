#pragma once

#include "core/error.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string_view>

namespace rakit::pack {

// A file that the host opened. It closes at the end of a scope.
class HostFile {
  public:
    // Opens the file at `place`. Gives Error::not_found when no file is there.
    [[nodiscard]] static std::expected<HostFile, Error> open(const rkpk_file_functions& functions,
                                                             std::string_view place) noexcept {
        void* file = nullptr;
        std::uint64_t size = 0;
        const rkpk_result result =
            functions.open(functions.user_data, place.data(), place.size(), &file, &size);
        if (result == RKPK_ERROR_NOT_FOUND) {
            return std::unexpected(Error::not_found);
        }
        if (result != RKPK_OK) {
            return std::unexpected(to_error(result));
        }
        return HostFile(functions, file, size);
    }

    ~HostFile() {
        if (functions_ != nullptr) {
            functions_->close(functions_->user_data, file_);
        }
    }
    HostFile(const HostFile&) = delete;
    HostFile& operator=(const HostFile&) = delete;
    HostFile(HostFile&& other) noexcept
        : functions_(other.functions_), file_(other.file_), size_(other.size_) {
        other.functions_ = nullptr;
    }
    HostFile& operator=(HostFile&&) = delete;

    // The size of the file at its open.
    [[nodiscard]] std::uint64_t size() const noexcept { return size_; }

    // Fills all of `buffer` from `position`. A file that ends before that
    // gives Error::file_read.
    [[nodiscard]] std::expected<void, Error>
    read_all(std::uint64_t position, std::span<unsigned char> buffer) const noexcept {
        std::size_t read_size = 0;
        const rkpk_result result = functions_->read(functions_->user_data, file_, position,
                                                    buffer.data(), buffer.size(), &read_size);
        if (result != RKPK_OK) {
            return std::unexpected(to_error(result));
        }
        if (read_size != buffer.size()) {
            return std::unexpected(Error::file_read);
        }
        return {};
    }

  private:
    HostFile(const rkpk_file_functions& functions, void* file, std::uint64_t size) noexcept
        : functions_(&functions), file_(file), size_(size) {}

    // The error for a result of the host that is not RKPK_OK. The header lets
    // the host give any value, so an unknown one must not go to the caller.
    static Error to_error(rkpk_result result) noexcept {
        return result == RKPK_ERROR_OUT_OF_MEMORY ? Error::out_of_memory : Error::file_read;
    }

    // Null after a move.
    const rkpk_file_functions* functions_;
    void* file_;
    std::uint64_t size_;
};

} // namespace rakit::pack
