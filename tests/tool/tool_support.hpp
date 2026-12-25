// Helpers of the tool tests: real files with UTF-8 names, and packs that the
// tool itself never makes.
#pragma once

#include "pack_writer.hpp"
#include "stored_packs.hpp"
#include "temporary_folder.hpp"

#include <algorithm>
#include <cstddef>
#include <expected>
#include <filesystem>
#include <fstream>
#include <initializer_list>
#include <ios>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace rakit::test {

inline std::filesystem::path native(std::string_view path) {
    return {std::u8string(path.begin(), path.end())};
}

// Writes a file of `folder`, and makes the folders above it.
inline void write(const TemporaryFolder& folder, std::string_view path, std::string_view text) {
    const std::filesystem::path file = native(folder.path()) / native(path);
    std::error_code ignored;
    std::filesystem::create_directories(file.parent_path(), ignored);
    std::ofstream(file, std::ios::binary) << text;
}

inline std::string read(const std::string& path) {
    return read_file(native(path));
}

// The names of all files and folders in `folder`, in byte order, with a space
// between them.
inline std::string names_in(const std::string& folder) {
    std::vector<std::string> names;
    std::error_code error;
    for (const auto& entry : std::filesystem::directory_iterator(native(folder), error)) {
        const std::u8string name = entry.path().filename().u8string();
        names.emplace_back(name.begin(), name.end());
    }
    std::ranges::sort(names);
    std::string text;
    for (const std::string& name : names) {
        text += text.empty() ? name : " " + name;
    }
    return text;
}

inline std::span<const unsigned char> as_bytes(std::string_view text) {
    return {reinterpret_cast<const unsigned char*>(text.data()), text.size()};
}

// Keeps a pack in memory. It can fail like a full disk.
class MemoryOutput final : public pack::tool::PackOutput {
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

struct NewFile {
    std::string_view path;
    std::string_view text;
};

// The bytes of a pack with `files`, which are in the order of their paths. The
// writer does not check the paths, so this also makes packs that `make`
// refuses.
inline std::string pack_of(std::initializer_list<NewFile> files) {
    MemoryOutput output;
    pack::tool::PackWriter writer(output);
    const bool is_added = std::ranges::all_of(files, [&writer](const NewFile& file) {
        return writer.add(file.path, as_bytes(file.text)).has_value();
    });
    return is_added && writer.finish() ? output.bytes() : "";
}

} // namespace rakit::test
