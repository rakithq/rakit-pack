#include "capi/capi.hpp"
#include "core/context.hpp"
#include "core/error.hpp"
#include "rakit_pack.h"

#include <cstddef>
#include <expected>
#include <string_view>

namespace {

using rakit::pack::Context;
using rakit::pack::Error;
using rakit::pack::capi::from_handle;
using rakit::pack::capi::read_struct;
using rakit::pack::capi::to_result;

// The size of the struct in its first release.
constexpr std::size_t source_desc_first_size = sizeof(rkpk_source_desc);

constexpr rkpk_source_flags known_flags = RKPK_SOURCE_NO_CHECKSUM;

// Checks a host description and adds a source from it.
std::expected<rkpk_source, Error> add_source(Context& context,
                                             const rkpk_source_desc& desc) noexcept {
    const std::expected<rkpk_source_desc, Error> settings =
        read_struct(desc, source_desc_first_size);
    if (!settings) {
        return std::unexpected(settings.error());
    }
    if (settings->place == nullptr || settings->place_length == 0 ||
        settings->place_length > RKPK_MAX_PLACE_LENGTH || (settings->flags & ~known_flags) != 0) {
        return std::unexpected(Error::invalid_argument);
    }
    const std::string_view place(settings->place, settings->place_length);
    switch (settings->kind) {
    case RKPK_SOURCE_KIND_FOLDER:
        return context.sources().add_folder(place, settings->flags);
    case RKPK_SOURCE_KIND_PACK:
        return context.sources().add_pack(place, settings->flags, context.files());
    default:
        return std::unexpected(Error::invalid_argument);
    }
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
    const std::expected<rkpk_source, Error> source = add_source(*from_handle(context), *desc);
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
