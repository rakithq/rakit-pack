// The debug runtime of MSVC shows a failed check, and a call of abort(), in a
// window. A CI runner has nobody to close it, so the program waits there
// without an end. A program with this file writes the message to its error
// output and stops.
#if defined(_MSC_VER) && defined(_DEBUG)

#include <crtdbg.h>
#include <cstdlib>
#include <initializer_list>

namespace {

const bool reports_go_to_stderr = [] {
    for (const int type : {_CRT_WARN, _CRT_ERROR, _CRT_ASSERT}) {
        _CrtSetReportMode(type, _CRTDBG_MODE_FILE);
        _CrtSetReportFile(type, _CRTDBG_FILE_STDERR);
    }
    _set_error_mode(_OUT_TO_STDERR);
    return true;
}();

} // namespace

#endif
