#if BW16_USB_POC
#include "mock_usb_transport.h"
#include "usb_owner.h"
#include "core/display.h"
#include "core/utils.h"
#include <globals.h>

void bw16UsbTestMenu() {
    using State = Bw16Session::State;
    using Role = UsbOwner::Role;
    MockUsb usb;
    Bw16SerialNet record{};
    Bw16Session session(usb);
    UsbOwner simulated(Role::Free);
    const char *states[] = {"Off", "Init", "Waiting", "Handshake", "Ready", "Scan", "Closing", "Error"};
    uint32_t tick = 0; // simulated time advances only on user actions
    int index = 0;
    // Reuse one callback and the same menu allocation across all actions.
    std::vector<Option> items;
    items.reserve(10);
    for (const char *label : {"USB HW locked", "SIM Off", "SIM Connect", "SIM PING",
                              "SIM INFO", "SIM Scan 5 GHz", "SIM Disconnect",
                              "SIM Cancel scan", "SIM Diagnostics", "Back"})
        items.push_back({label, []{}});
    while (!returnToMenu) {
        items[1].label = String("SIM ") + states[int(session.state())];
        index = loopOptions(items, MENU_TYPE_SUBMENU, "BW16 USB Test", index);
        if (index < 0 || index >= 9 || returnToMenu) break;
        String msg = "SIM: Connect first";
        if (index == 0) {
            msg = boardUsbOwner().current() == Role::Console ? "PHY: CDC reserved" : "PHY: unavailable";
        } else if (index == 1) {
            msg = simulated.current() == Role::Host ? "SIM owner: host" : "SIM owner: free";
        } else if (index == 2) {
            session.stop();
            simulated.release(Role::Host);
            if (simulated.claim(Role::Host)) {
                usb.sent.clear();
                usb.attached = true;
                session.start(++tick);
                session.poll(++tick);
                msg = session.state() == State::Connecting ? "SIM: PING sent" : "SIM: open failed";
            }
        } else if (index == 3 && usb.sent == "PING\n" && session.state() == State::Connecting) {
            session.poll(++tick);
            msg = usb.sent == "PING\nINFO\n" ? "SIM: PONG OK" : "SIM: PONG error";
        } else if (index == 4 && usb.sent == "PING\nINFO\n" && session.state() == State::Connecting) {
            session.poll(++tick);
            msg = session.state() == State::Connected ? "SIM INFO: 0.8.1" : "SIM: INFO error";
        } else if (index == 6 && usb.running) {
            usb.attached = false;
            session.poll(++tick);
            msg = session.fault() == Bw16Session::Fault::Removed ? "SIM: removed" : "SIM: error";
        } else if ((index == 5 || index == 7) && session.scan(++tick, &record, 1)) {
            usb.chunk = 12;
            session.poll(++tick);
            if (index == 7) {
                session.cancel();
                simulated.release(Role::Host);
                msg = "SIM: cancelled";
            } else {
                for (int i = 0; i < 20 && session.state() == State::Scanning; ++i) session.poll(++tick);
                msg = session.count() == 1 ? String("SIM: 1 ch ") + record.channel : "SIM: scan error";
            }
            usb.chunk = 128;
        } else if (index == 8) {
            msg = String("SIM open ") + usb.starts + " err " + int(session.fault());
        }
        displayInfo(msg, true);
    }
}
#endif
