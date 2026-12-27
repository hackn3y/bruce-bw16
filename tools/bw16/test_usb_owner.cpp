#include "usb_owner.h"
#include "usb_boot_policy.h"
#include "mock_usb_transport.h"
#include <cstdio>

int main() {
    using namespace Bw16Boot;
    Request next;
    for (auto cause : {Reset::Cold, Reset::RequestedSoftware, Reset::Watchdog, Reset::Other}) {
        next.once = true;
        assert(plannedBoot(next, cause) == Mode::Normal && !next.once);
        next.once = true;
        Mode simulated = consume(next, cause, true);
        assert((simulated == Mode::HostOnly) == (cause == Reset::RequestedSoftware));
        assert(consume(next, Reset::RequestedSoftware, true) == Mode::Normal);
    }
    using Role = UsbOwner::Role;
    UsbOwner owner;
    assert(!bw16HardwareValidated);
    assert(!owner.claim(Role::Host));
    assert(!owner.release(Role::TinyUsb));
    assert(owner.release(Role::Console));
    for (auto role : {Role::TinyUsb, Role::Hid, Role::Console, Role::Recovery}) {
        UsbOwner occupied(role);
        assert(!occupied.claim(Role::Host));
    }
    MockUsb usb;
    for (unsigned i = 0; i < 100; ++i) {
        assert(owner.claim(Role::Host));
        assert(!owner.claim(Role::Host) && !owner.claim(Role::Hid));
        {
            Bw16Session session(usb);
            session.start(0);
            session.poll(0);
            session.poll(1);
            session.poll(2);
            assert(session.state() == Bw16Session::State::Connected);
        }
        assert(!usb.pending && !usb.running);
        assert(owner.release(Role::Host));
    }
    assert(usb.starts == 100 && usb.closes == 100 && usb.ends == 100);
    assert(owner.claim(Role::Host));
    assert(owner.retireHost());
    assert(!owner.release(Role::Recovery) && !owner.claim(Role::Console));
    assert(boardUsbOwner().current() == Role::Console);
    puts("USB owner tests passed (100 mock lifecycle cycles and recovery lock)");
}
