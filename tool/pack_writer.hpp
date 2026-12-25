#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace rakit::pack::tool {

// Where the bytes of a new pack go.
class PackOutput {
  public:
    PackOutput() = default;
    virtual ~PackOutput() = default;
    PackOutput(const PackOutput&) = delete;
    PackOutput& operator=(const PackOutput&) = delete;
    PackOutput(PackOutput&&) = delete;
    PackOutput& operator=(PackOutput&&) = delete;

    // Writes bytes after all bytes before.
    [[nodiscard]] virtual std::expected<void, std::error_code>
    append(std::span<const unsigned char> bytes) = 0;
    // Writes bytes over the first ones. The writer calls it one time, at the
    // end.
    [[nodiscard]] virtual std::expected<void, std::error_code>
    replace_start(std::span<const unsigned char> bytes) = 0;
};

// Turns files into the bytes of a pack (docs/pack-format.md). The header needs
// the size and the checksum of the file list, so it is all zeros until
// finish(): a pack that stops in the middle is never a valid one.
//
// The writer does not check the paths and their order. The reader does, and
// the tool reads each new pack before it uses it.
class PackWriter {
  public:
    explicit PackWriter(PackOutput& output) noexcept : output_(&output) {}

    // Adds the next file. The files come in the byte order of their paths,
    // which have no "/" at the start.
    [[nodiscard]] std::expected<void, std::error_code> add(std::string_view path,
                                                           std::span<const unsigned char> bytes);
    // Writes the file list and the header.
    [[nodiscard]] std::expected<void, std::error_code> finish();

    // The number of bytes of the pack so far.
    [[nodiscard]] std::uint64_t size() const noexcept { return size_; }

  private:
    [[nodiscard]] std::expected<void, std::error_code> append(std::span<const unsigned char> bytes);
    // Goes to the position of the next file or of the file list.
    [[nodiscard]] std::expected<void, std::error_code> align();

    PackOutput* output_;
    std::uint64_t size_ = 0;
    std::uint32_t file_count_ = 0;
    std::vector<unsigned char> entries_;
    std::string paths_;
};

} // namespace rakit::pack::tool
