#include "usb/usb_host.h"
#include "usb/cdc_acm_host.h"
#include "usb/vcp_ch34x.h"

static_assert(NANJING_QINHENG_MICROE_VID == 0x1A86 && CH340_PID_1 == 0x7523);

// Compile-only POC. This file intentionally does not install or initialize USB
// host hardware, open a device, or activate OTG.
extern "C" void app_main(void) {
    // Force link resolution without calling any driver function.
    [[maybe_unused]] auto volatile host = &usb_host_install;
    [[maybe_unused]] auto volatile cdc = &cdc_acm_host_install;
    [[maybe_unused]] auto volatile bridge = &ch34x_vcp_open;
}
