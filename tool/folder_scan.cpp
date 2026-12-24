#include "folder_scan.hpp"

#include "path_problems.hpp"
#include "text.hpp"

#include <algorithm>
#include <filesystem>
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
    if (name.ends_with(".rkpk")) {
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
        std::ranges::sort(scan_.problems, {}, &Problem::path);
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
        // status() follows a link, and symlink_status() does not. A failure
        // gives a type that is not a file and not a folder.
        std::error_code ignored;
        const std::filesystem::file_type type = entry.status(ignored).type();
        const std::filesystem::file_type own_type = entry.symlink_status(ignored).type();
        if (type == std::filesystem::file_type::directory) {
            // A link can lead back to a folder above it, and then the scan
            // would not end. A junction of Windows is such a link too.
            if (own_type != std::filesystem::file_type::directory) {
                scan_.ignored.push_back({.path = std::move(path), .reason = "a link to a folder"});
                return;
            }
            pending_.push_back({.place = entry.path(), .path = std::move(path)});
            return;
        }
        if (type == std::filesystem::file_type::regular) {
            if (std::filesystem::equivalent(entry.path(), pack_, ignored)) {
                scan_.ignored.push_back({.path = std::move(path), .reason = "the pack itself"});
                return;
            }
            scan_.files.push_back(std::move(path));
            return;
        }
        const bool is_broken_link = type == std::filesystem::file_type::not_found;
        scan_.problems.push_back({
            .path = std::move(path),
            .reason =
                is_broken_link ? "a link to a file that is not there" : "not a file or a folder",
        });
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
