// Tests of the pack writer: files go in, and the bytes of a pack come out.
#include "pack_writer.hpp"
#include "rakit_test.hpp"
#include "stored_packs.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <span>
#include <string>
#include <string_view>
#include <system_error>

using rakit::pack::tool::PackOutput;
using rakit::pack::tool::PackWriter;
using rakit::test::read_packs_file;
using rakit::test::version_1_files;

namespace {

std::span<const unsigned char> as_bytes(std::string_view text) {
    return {reinterpret_cast<const unsigned char*>(text.data()), text.size()};
}

// Keeps a pack in memory. It can fail like a full disk.
class MemoryOutput final : public PackOutput {
  public:
    std::expected<void, std::error_code> append(std::span<const unsigned char> bytes) override {
        if (writes_left_ == 0) {
            return std::unexpected(std::make_error_code(std::errc::no_space_on_device));
        }
        --writes_left_;
        bytes_.append(bytes.begin(), bytes.end());
        return {};
    }
    std::expected<void, std::error_code>
    replace_start(std::span<const unsigned char> bytes) override {
        if (writes_left_ == 0) {
            return std::unexpected(std::make_error_code(std::errc::no_space_on_device));
        }
        --writes_left_;
        std::ranges::copy(bytes, bytes_.begin());
        return {};
    }

    void fail_after(std::size_t writes) noexcept { writes_left_ = writes; }
    [[nodiscard]] const std::string& bytes() const noexcept { return bytes_; }

  private:
    std::string bytes_;
    std::size_t writes_left_ = 1000;
};

// Writes the files of the stored pack.
std::expected<void, std::error_code> write_version_1(PackOutput& output) {
    PackWriter writer(output);
    for (const auto& file : version_1_files) {
        const std::string bytes = read_packs_file("version-1/" + std::string(file.path));
        if (const auto added = writer.add(file.path, as_bytes(bytes)); !added) {
            return added;
        }
    }
    return writer.finish();
}

} // namespace

TEST_CASE("pack writer gives the stored pack byte for byte") {
    MemoryOutput output;
    REQUIRE(write_version_1(output).has_value());
    CHECK(output.bytes() == read_packs_file("version-1.rkpk"));
}

TEST_CASE("pack writer gives a header only when there are no files") {
    MemoryOutput output;
    PackWriter writer(output);
    REQUIRE(writer.finish().has_value());
    CHECK(writer.size() == 64);
    // From make_version_1.py, for an empty folder.
    constexpr std::string_view expected(
        "RKPK\x01\0\0\0\x40\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
        "\x99\xE9\xD8\x51\x37\xDB\x46\xEF\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0\0"
        "\xA5\xFE\xE4\xAE\x28\xDB\x81\xA5",
        64);
    CHECK(output.bytes() == expected);
}

TEST_CASE("pack writer reports each failed write") {
    std::size_t writes = 0;
    for (; writes < 1000; ++writes) {
        MemoryOutput output;
        output.fail_after(writes);
        const std::expected<void, std::error_code> written = write_version_1(output);
        if (written) {
            break;
        }
        CHECK(written.error() == std::errc::no_space_on_device);
        // The header comes last, so a part of a pack has no mark.
        CHECK(!output.bytes().starts_with("RKPK"));
    }
    CHECK(writes > version_1_files.size());
    CHECK(writes < 1000);
}
