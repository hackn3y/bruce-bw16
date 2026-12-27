#include <Arduino.h>
#include "usb/usb_host.h"
#include "usb/cdc_acm_host.h"
#include "usb/vcp_ch34x.h"

// Compile and link only. No host install or device access.
void setup() {
    [[maybe_unused]] auto volatile host = &usb_host_install;
    [[maybe_unused]] auto volatile cdc = &cdc_acm_host_install;
    [[maybe_unused]] auto volatile bridge = &ch34x_vcp_open;
}
void loop() {}
