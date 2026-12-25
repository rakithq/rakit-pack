#include "path_problems.hpp"

#include "core/utf8.hpp"
#include "rakit_pack.h"
#include "text.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <map>
#include <set>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace rakit::pack::tool {
namespace {

bool is_control_character(char character) noexcept {
    constexpr unsigned char first_printable = 0x20;
    constexpr unsigned char delete_character = 0x7F;
    const auto byte = static_cast<unsigned char>(character);
    return byte < first_printable || byte == delete_character;
}

// The names from
// https://learn.microsoft.com/en-us/windows/win32/fileio/naming-a-file
// An extension changes nothing: "nul.txt" is the device too. Windows also
// ignores the spaces before the extension.
bool is_device_name(std::string_view name) {
    constexpr auto devices = std::to_array<std::string_view>({"con", "prn", "aux", "nul"});
    constexpr auto numbered_devices = std::to_array<std::string_view>({"com", "lpt"});
    constexpr auto numbers = std::to_array<std::string_view>(
        {"1", "2", "3", "4", "5", "6", "7", "8", "9", "¹", "²", "³"});
    name = name.substr(0, name.find('.'));
    const std::string base = ascii_lowercase(name.substr(0, name.find_last_not_of(' ') + 1));
    if (std::ranges::contains(devices, base)) {
        return true;
    }
    return std::ranges::any_of(numbered_devices, [&](std::string_view device) {
        return base.starts_with(device) &&
               std::ranges::contains(numbers, std::string_view(base).substr(device.size()));
    });
}

// The reasons why no pack can have this name of a file or a folder.
std::vector<std::string> name_problems(std::string_view name) {
    if (!is_valid_utf8(name)) {
        return {"the name is not valid UTF-8"};
    }
    std::vector<std::string> reasons;
    if (std::ranges::any_of(name, is_control_character)) {
        reasons.emplace_back("the name has a control character");
    }
    for (const char refused : std::string_view(R"(\:<>"|?*)")) {
        if (name.contains(refused)) {
            reasons.push_back(std::string("the name has the character ") + refused);
        }
    }
    if (name.ends_with('.')) {
        reasons.emplace_back("the name ends with a dot");
    }
    if (name.ends_with(' ')) {
        reasons.emplace_back("the name ends with a space");
    }
    if (is_device_name(name)) {
        reasons.emplace_back("the name is a device name of Windows");
    }
    return reasons;
}

// The path of each folder above the file, and then the path of the file.
std::vector<std::string_view> steps_to(std::string_view path) {
    std::vector<std::string_view> steps;
    for (std::size_t end = path.find('/'); end != std::string_view::npos;
         end = path.find('/', end + 1)) {
        steps.push_back(path.substr(0, end));
    }
    steps.push_back(path);
    return steps;
}

// Finds the bad names. Each folder counts one time.
void find_bad_names(std::span<const std::string> paths, std::vector<Problem>& problems) {
    std::set<std::string_view> seen;
    for (const std::string& path : paths) {
        for (const std::string_view step : steps_to(path)) {
            if (!seen.insert(step).second) {
                continue;
            }
            // npos + 1 is 0: a step with no "/" is a name.
            for (std::string& reason : name_problems(step.substr(step.rfind('/') + 1))) {
                problems.push_back({.path = std::string(step), .reason = std::move(reason)});
            }
        }
        if (path.size() > RKPK_MAX_PATH_LENGTH) {
            problems.push_back({
                .path = path,
                .reason =
                    "the path is longer than " + std::to_string(RKPK_MAX_PATH_LENGTH) + " bytes",
            });
        }
    }
}

// Finds the files that differ only in ASCII letters from a file before them,
// and the folders that differ so from a file, or that are a file too. Only a
// pack can have the last ones.
void find_equal_paths(std::span<const std::string> paths, std::vector<Problem>& problems) {
    std::map<std::string, std::string_view> files;
    const auto add_problem = [&problems](std::string_view path, std::string_view other) {
        // Two files of a pack never have the same path, so one is a folder.
        problems.push_back({
            .path = std::string(path),
            .reason = path == other ? "the name of a file and of a folder"
                                    : "differs from " + std::string(other) +
                                          " only in uppercase and lowercase letters",
        });
    };
    for (const std::string& path : paths) {
        const auto [first, is_new] = files.emplace(ascii_lowercase(path), path);
        if (!is_new) {
            add_problem(path, first->second);
        }
    }
    std::set<std::string_view> seen;
    for (const std::string& path : paths) {
        for (const std::string_view step : steps_to(path)) {
            if (step.size() == path.size() || !seen.insert(step).second) {
                continue;
            }
            if (const auto file = files.find(ascii_lowercase(step)); file != files.end()) {
                add_problem(step, file->second);
            }
        }
    }
}

} // namespace

std::string problem_text(std::span<const Problem> problems, const std::string& last) {
    std::string text;
    for (const Problem& problem : problems) {
        text += "rakit-pack: " + printable(problem.path) + ": " + printable(problem.reason) + "\n";
    }
    return text + "rakit-pack: " + last + "\n";
}

std::vector<Problem> find_path_problems(std::span<const std::string> paths) {
    std::vector<Problem> problems;
    find_bad_names(paths, problems);
    find_equal_paths(paths, problems);
    return problems;
}

} // namespace rakit::pack::tool
