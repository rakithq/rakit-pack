#pragma once

#include "pack_writer.hpp"

#include <cstdio>
#include <expected>
#include <filesystem>
#include <span>
#include <system_error>

namespace rakit::pack::tool {

// A new file that is removed at the end of the scope, if keep() or replace()
// did not succeed before that. Thus an error leaves no part of a file.
class TemporaryFile final : public PackOutput {
  public:
    // Makes a file for a new pack, with a name that no other file in `folder`
    // has. This is the folder of the pack: only then can the file replace the
    // old pack in one step. The name starts with a dot, so that `make` ignores
    // the file of a run that was stopped.
    [[nodiscard]] static std::expected<TemporaryFile, std::error_code>
    create(const std::filesystem::path& folder);
    // Makes the file `path`. Fails when something is there already.
    [[nodiscard]] static std::expected<TemporaryFile, std::error_code>
    create_at(const std::filesystem::path& path);

    ~TemporaryFile() override;
    TemporaryFile(const TemporaryFile&) = delete;
    TemporaryFile& operator=(const TemporaryFile&) = delete;
    TemporaryFile(TemporaryFile&& other) noexcept;
    TemporaryFile& operator=(TemporaryFile&&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const noexcept { return path_; }

    [[nodiscard]] std::expected<void, std::error_code>
    append(std::span<const unsigned char> bytes) override;
    [[nodiscard]] std::expected<void, std::error_code>
    replace_start(std::span<const unsigned char> bytes) override;

    // Closes the file, which then stays with its name. This does not wait for
    // the disk.
    [[nodiscard]] std::expected<void, std::error_code> keep();
    // Closes the file when all of its bytes are on the disk.
    [[nodiscard]] std::expected<void, std::error_code> close();
    // Gives the closed file the name `path`, and replaces the file there.
    [[nodiscard]] std::expected<void, std::error_code> replace(const std::filesystem::path& path);

  private:
    TemporaryFile(std::filesystem::path path, std::FILE* file);

    // Empty when there is nothing to remove.
    std::filesystem::path path_;
    // Null after close().
    std::FILE* file_;
};

} // namespace rakit::pack::tool
