#include "capi/capi.hpp"
#include "core/context.hpp"
#include "core/error.hpp"
#include "core/source_list.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <expected>
#include <string_view>

namespace {

using rakit::pack::Error;
using rakit::pack::SourceList;
using rakit::pack::capi::from_handle;
using rakit::pack::capi::read_struct;
using rakit::pack::capi::to_result;

// The size of the struct in its first release.
constexpr std::size_t source_desc_first_size = sizeof(rkpk_source_desc);

// Checks a host description and adds a source from it.
std::expected<rkpk_source, Error> add_source(SourceList& sources,
                                             const rkpk_source_desc& desc) noexcept {
    const std::expected<rkpk_source_desc, Error> settings =
        read_struct(desc, source_desc_first_size);
    if (!settings) {
        return std::unexpected(settings.error());
    }
    if (settings->kind != RKPK_SOURCE_KIND_FOLDER || settings->place == nullptr ||
        settings->place_length == 0 || settings->place_length > RKPK_MAX_PLACE_LENGTH) {
        return std::unexpected(Error::invalid_argument);
    }
    return sources.add_folder(std::string_view(settings->place, settings->place_length));
}

} // namespace

extern "C" rkpk_result rkpk_source_add(rkpk_context* context, const rkpk_source_desc* desc,
                                       rkpk_source* out_source) {
    if (out_source == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    *out_source = 0;
    if (context == nullptr || desc == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<rkpk_source, Error> source =
        add_source(from_handle(context)->sources(), *desc);
    if (!source) {
        return to_result(source.error());
    }
    *out_source = *source;
    return RKPK_OK;
}

extern "C" rkpk_result rkpk_source_remove(rkpk_context* context, rkpk_source source) {
    if (context == nullptr) {
        return RKPK_ERROR_INVALID_ARGUMENT;
    }
    const std::expected<void, Error> removed = from_handle(context)->sources().remove(source);
    return removed ? RKPK_OK : to_result(removed.error());
}
