// The namespace of the desktop family files in this library. Each library
// has its own copy of this file with its own namespace, so that two static
// libraries with copies of the same desktop code can link into one program
// (the desktop helpers ADR in docs/adr).
#pragma once

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage): a namespace name cannot come from a constant.
#define RAKIT_DESKTOP_NAMESPACE rakit::pack::desktop
