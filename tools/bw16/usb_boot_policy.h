#pragma once
#include "usb_owner.h"

// Model only. No RTC writes, reset, USB routing or calls from startup.
// A future bootloader/early framework hook must consume a one-shot request
// before Arduino initializes HWCDC. Any unexpected reset goes to normal boot.
namespace Bw16Boot {
enum class Reset { Cold, RequestedSoftware, Watchdog, Other };
enum class Mode { Normal, HostOnly };

struct Request {
    bool once = false;
};

inline Mode consume(Request &request, Reset cause, bool approved) {
    const bool requested = request.once;
    request.once = false;
    return (requested && approved && cause == Reset::RequestedSoftware)
        ? Mode::HostOnly : Mode::Normal;
}

inline Mode plannedBoot(Request &request, Reset cause) {
    return consume(request, cause, bw16HardwareValidated);
}
} // namespace Bw16Boot
