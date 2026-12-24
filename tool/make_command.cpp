#include "make_command.hpp"

#include "core/context.hpp"
#include "core/error.hpp"
#include "core/host_allocator.hpp"
#include "folder_scan.hpp"
#include "pack_writer.hpp"
#include "path_problems.hpp"
#include "rakit_pack.h"
#include "rakit_pack_desktop.h"
#include "temporary_file.hpp"
#include "text.hpp"
#include "tool.hpp"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <filesystem>
#include <iterator>
#include <new>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace rakit::pack::tool {
namespace {

void* allocate(void* /*user_data*/, std::size_t size, std::size_t alignment,
               rkpk_memory_tag /*tag*/) noexcept {
    return ::operator new(size, std::align_val_t(alignment), std::nothrow);
}

void deallocate(void* /*user_data*/, void* memory, std::size_t /*size*/, std::size_t alignment,
                rkpk_memory_tag /*tag*/) noexcept {
    ::operator delete(memory, std::align_val_t(alignment));
}

std::string_view error_text(Error error) {
    switch (error) {
    case Error::out_of_memory:
        return "not enough memory";
    case Error::invalid_pack:
    case Error::unsupported_pack:
    case Error::checksum:
        return "the bytes on the disk are wrong";
    default:
        return "cannot read the file";
    }
}

// The library with one source, on the files of the operating system. The tool
// reads the folder and the new pack in the same way as a game.
class Library {
  public:
    Library()
        : files_(desktop_files()),
          context_(HostAllocator(
                       {.user_data = nullptr, .allocate = &allocate, .deallocate = &deallocate}),
                   files_) {}

    std::expected<void, Error> add_folder(const std::string& place) {
        return without_handle(
            context_.sources().add_folder({.place = place, .start_path = {}, .flags = 0}));
    }
    std::expected<void, Error> add_pack(const std::string& place) {
        // The tool wants the files of the pack, not the ones next to it.
        return without_handle(context_.sources().add_pack(
            {.place = place, .start_path = {}, .flags = RKPK_SOURCE_NO_LOOSE_FILES},
            context_.files()));
    }

    // Loads the file at `path`, and gives its bytes to `use` before it releases
    // them.
    template <class Use> std::expected<void, Error> load(std::string_view path, Use use) {
        const std::expected<LoadedFile, Error> file = context_.load(path);
        if (!file) {
            return std::unexpected(file.error());
        }
        use(std::span(static_cast<const unsigned char*>(file->data), file->size));
        if (file->data != nullptr) {
            context_.release(*file);
        }
        return {};
    }

  private:
    static rkpk_file_functions desktop_files() {
        rkpk_file_functions files{};
        files.struct_size = sizeof(files);
        // The only failures are a null pointer and a wrong size.
        static_cast<void>(rkpk_desktop_files_get_functions(&files));
        return files;
    }
    static std::expected<void, Error>
    without_handle(const std::expected<rkpk_source, Error>& source) {
        if (!source) {
            return std::unexpected(source.error());
        }
        return {};
    }

    rkpk_file_functions files_;
    Context context_;
};

// Writes the files of `folder` into `output`.
std::optional<Problem> write_pack(const std::string& folder, std::span<const std::string> files,
                                  PackWriter& writer, const std::string& pack) {
    const auto write_problem = [&pack](const std::error_code& error) {
        return Problem{.path = pack, .reason = "cannot write the pack: " + error.message()};
    };
    Library library;
    if (const auto added = library.add_folder(folder); !added) {
        return Problem{.path = folder, .reason = std::string(error_text(added.error()))};
    }
    for (const std::string& path : files) {
        std::expected<void, std::error_code> written;
        const std::expected<void, Error> loaded = library.load(
            path, [&](std::span<const unsigned char> bytes) { written = writer.add(path, bytes); });
        if (!loaded) {
            return Problem{.path = path, .reason = std::string(error_text(loaded.error()))};
        }
        if (!written) {
            return write_problem(written.error());
        }
    }
    if (const auto finished = writer.finish(); !finished) {
        return write_problem(finished.error());
    }
    return std::nullopt;
}

// The place of the folder for the library. The library joins the place and a
// path itself. With a full name and a "/" at the end, it cannot find another
// folder than the scan: "C:" is the working folder of a drive, and "C:/a.txt"
// is not in it.
std::expected<std::string, std::string> library_place(const std::string& folder) {
    std::error_code error;
    const std::filesystem::path full = std::filesystem::absolute(to_path(folder), error);
    if (error) {
        return std::unexpected("cannot read the folder: " + error.message());
    }
    std::string place = to_utf8(full / "");
    if (place.size() > RKPK_MAX_PLACE_LENGTH) {
        return std::unexpected("the full name of the folder is longer than " +
                               std::to_string(RKPK_MAX_PLACE_LENGTH) + " bytes");
    }
    return place;
}

// The file that the new pack replaces, or a new name. A link stays, and the
// pack that it points to gets the new bytes.
std::expected<std::filesystem::path, std::string> replaced_place(const std::string& pack) {
    std::filesystem::path place = to_path(pack);
    std::error_code error;
    const std::filesystem::file_type type = std::filesystem::status(place, error).type();
    if (type == std::filesystem::file_type::not_found) {
        return place;
    }
    if (type == std::filesystem::file_type::regular) {
        if (std::filesystem::is_symlink(place, error)) {
            place = std::filesystem::canonical(place, error);
        }
        if (!error) {
            return place;
        }
    }
    return std::unexpected(error ? "cannot write the pack: " + error.message()
                                 : "the pack cannot replace this, it is not a file");
}

// Makes the pack at `pack`, and gives its size in `out_size`.
std::optional<Problem> write_and_replace(const std::string& folder,
                                         std::span<const std::string> files,
                                         const std::string& pack, std::uint64_t& out_size) {
    const std::expected<std::filesystem::path, std::string> place = replaced_place(pack);
    if (!place) {
        return Problem{.path = pack, .reason = place.error()};
    }
    std::expected<TemporaryFile, std::error_code> file =
        TemporaryFile::create(place->parent_path());
    if (!file) {
        return Problem{.path = pack, .reason = "cannot write the pack: " + file.error().message()};
    }
    PackWriter writer(*file);
    if (auto problem = write_pack(folder, files, writer, pack)) {
        return problem;
    }
    if (const auto closed = file->close(); !closed) {
        return Problem{
            .path = pack,
            .reason = "cannot write the pack: " + closed.error().message(),
        };
    }
    // This finds a mistake of the writer, and bytes that did not get into the
    // file, before the old pack is gone.
    if (const auto checked = check_pack(file->path(), files); !checked) {
        return Problem{
            .path = pack,
            .reason = std::string("the new pack did not pass the check: ") +
                      std::string(error_text(checked.error())),
        };
    }
    if (const auto replaced = file->replace(*place); !replaced) {
        return Problem{
            .path = pack,
            .reason = "cannot replace the old pack: " + replaced.error().message(),
        };
    }
    out_size = writer.size();
    return std::nullopt;
}

std::string problem_text(std::span<const Problem> problems) {
    std::string text;
    for (const Problem& problem : problems) {
        text += "rakit-pack: " + printable(problem.path) + ": " + printable(problem.reason) + "\n";
    }
    return text + "rakit-pack: no pack was made\n";
}

} // namespace

std::expected<void, Error> check_pack(const std::filesystem::path& place,
                                      std::span<const std::string> files) {
    Library library;
    if (const auto added = library.add_pack(to_utf8(place)); !added) {
        return added;
    }
    for (const std::string& path : files) {
        // The load compares the checksum.
        if (const auto loaded = library.load(path, [](std::span<const unsigned char>) {});
            !loaded) {
            return loaded;
        }
    }
    return {};
}

ToolResult make_pack(const std::string& folder, const std::string& pack) {
    const std::expected<std::string, std::string> place = library_place(folder);
    if (!place) {
        const Problem problem{.path = folder, .reason = place.error()};
        return {
            .exit_code = exit_problem,
            .output = {},
            .problems = problem_text({&problem, 1}),
        };
    }
    FolderScan scan = scan_folder(to_path(folder), to_path(pack));
    std::ranges::move(find_path_problems(scan.files), std::back_inserter(scan.problems));
    std::ranges::stable_sort(scan.problems, {}, &Problem::path);

    ToolResult result;
    for (const Problem& ignored : scan.ignored) {
        result.output += "ignored: " + printable(ignored.path) + ": " + ignored.reason + "\n";
    }
    std::uint64_t size = 0;
    if (scan.problems.empty()) {
        if (const auto problem = write_and_replace(*place, scan.files, pack, size)) {
            scan.problems.push_back(*problem);
        }
    }
    if (!scan.problems.empty()) {
        result.exit_code = exit_problem;
        result.problems = problem_text(scan.problems);
        return result;
    }
    const std::size_t count = scan.files.size();
    result.output += printable(pack) + ": " + std::to_string(count) +
                     (count == 1 ? " file, " : " files, ") + std::to_string(size) + " bytes\n";
    return result;
}

} // namespace rakit::pack::tool
