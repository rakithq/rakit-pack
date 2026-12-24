#include "folder_scan.hpp"

#include "core/pack_format.hpp"
#include "path_problems.hpp"
#include "text.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <ios>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

namespace rakit::pack::tool {
namespace {

// A folder that the scan did not read yet.
struct PendingFolder {
    std::filesystem::path place;
    // Empty for the folder of the scan.
    std::string path;
};

// The reason to ignore a file or a folder, or no text. The names say it alone,
// so a link or a pipe with such a name is no problem.
std::string_view ignore_reason(std::string_view name) {
    if (name.starts_with('.')) {
        return "the name starts with a dot";
    }
    // On Windows, "OLD.RKPK" is a pack too, and all systems make the same pack.
    if (ascii_lowercase(name).ends_with(".rkpk")) {
        return "the name ends with .rkpk";
    }
    return {};
}

class Scanner {
  public:
    explicit Scanner(std::filesystem::path pack) : pack_(std::move(pack)) {}

    // The scan keeps its own list of folders: a function that calls itself
    // could use all of the stack.
    FolderScan scan(const std::filesystem::path& folder) {
        pending_.push_back({.place = folder, .path = {}});
        while (!pending_.empty()) {
            const PendingFolder next = std::move(pending_.back());
            pending_.pop_back();
            read_folder(next);
        }
        std::ranges::sort(scan_.files);
        std::ranges::sort(scan_.ignored, {}, &Problem::path);
        return std::move(scan_);
    }

  private:
    void read_folder(const PendingFolder& folder) {
        std::error_code error;
        std::filesystem::directory_iterator entry(folder.place, error);
        while (!error && entry != std::filesystem::directory_iterator()) {
            const std::string name = to_utf8(entry->path().filename());
            add_entry(*entry, folder.path.empty() ? name : folder.path + "/" + name, name);
            entry.increment(error);
        }
        if (error) {
            // The folder of the scan has no path, so its place names it.
            scan_.problems.push_back({
                .path = folder.path.empty() ? to_utf8(folder.place) : folder.path,
                .reason = "cannot read the folder: " + error.message(),
            });
        }
    }

    void add_entry(const std::filesystem::directory_entry& entry, std::string path,
                   const std::string& name) {
        if (const std::string_view reason = ignore_reason(name); !reason.empty()) {
            scan_.ignored.push_back({.path = std::move(path), .reason = std::string(reason)});
            return;
        }
        // status() follows a link, and symlink_status() does not.
        std::error_code error;
        std::error_code ignored;
        const std::filesystem::file_type type = entry.status(error).type();
        switch (type) {
        case std::filesystem::file_type::directory:
            // A link can lead back to a folder above it, and then the scan
            // would not end. A junction of Windows is such a link too.
            if (entry.symlink_status(ignored).type() != type) {
                scan_.ignored.push_back({.path = std::move(path), .reason = "a link to a folder"});
                return;
            }
            pending_.push_back({.place = entry.path(), .path = std::move(path)});
            return;
        case std::filesystem::file_type::regular:
            if (std::filesystem::equivalent(entry.path(), pack_, ignored)) {
                add_own_pack(std::move(path));
                return;
            }
            scan_.files.push_back(std::move(path));
            return;
        case std::filesystem::file_type::not_found:
            add_problem(std::move(path), "a link to a file that is not there");
            return;
        default:
            add_problem(std::move(path), error ? "cannot read the file: " + error.message()
                                               : "not a file or a folder");
        }
    }

    // The new pack has the name of a file in the folder. That is right for the
    // pack of an earlier run, but a game file must not go away.
    void add_own_pack(std::string path) {
        std::array<char, format::mark.size()> start{};
        std::ifstream(pack_, std::ios::binary).read(start.data(), start.size());
        if (std::string_view(start.data(), start.size()) != format::mark) {
            add_problem(std::move(path), "the pack would replace this file");
            return;
        }
        scan_.ignored.push_back({.path = std::move(path), .reason = "the pack itself"});
    }

    void add_problem(std::string path, std::string reason) {
        scan_.problems.push_back({.path = std::move(path), .reason = std::move(reason)});
    }

    std::filesystem::path pack_;
    std::vector<PendingFolder> pending_;
    FolderScan scan_;
};

} // namespace

FolderScan scan_folder(const std::filesystem::path& folder, const std::filesystem::path& pack) {
    return Scanner(pack).scan(folder);
}

} // namespace rakit::pack::tool
