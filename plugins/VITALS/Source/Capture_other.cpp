// VITALS: computer audio isn't captured directly on this system (Linux: pick the "Monitor of ..." input instead)
#if ! defined(_WIN32) && ! defined(__APPLE__)
#include "Capture.h"
namespace vt
{
std::unique_ptr<SystemCapture> SystemCapture::create() { return nullptr; }
std::string SystemCapture::unsupportedReason() { return "use your sound system's monitor input on Linux"; }
}
#endif
