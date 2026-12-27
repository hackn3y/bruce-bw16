#define BW16_USB_POC 1
#define BW16_MOCK_DRIVERS 1
#include "ch340_transport.cpp"
#include <cstdio>

int main() {
    using Role = UsbOwner::Role;
    using State = Bw16Session::State;
    using Fault = Bw16Session::Fault;
    assert(!bw16PhysicalTransport());
    fake.allow = true;
    Bw16Session s(*bw16PhysicalTransport());
    s.start(0);
    s.poll(1);
    assert(!fake.host && s.fault() == Fault::Transport);
    assert(boardUsbOwner().release(Role::Console));
    for (auto fault : {FakeDriver::Host, FakeDriver::Task, FakeDriver::Cdc,
#ifdef BW16_STANDALONE_DIAGNOSTIC
                       FakeDriver::Root,
#endif
                       FakeDriver::Tx}) {
        fake.failure = fault;
        s.start(0);
        s.poll(1);
        if (fault == FakeDriver::Tx) {
            fake.config.new_dev_cb(&fake.desc);
            s.poll(2);
        }
        assert(s.fault() == Fault::Transport && s.state() == State::Error);
        assert(!fake.host && !fake.cdc && !fake.worker && !fake.stream && !fake.dev);
        assert(boardUsbOwner().current() == Role::Free);
    }
    fake.failure = FakeDriver::None;
    fake.rootStarts = 0;
    for (int i = 0; i < 100; ++i) {
        s.start(0);
        s.poll(1);
        usb_device_desc_t other{0x1a86, 0x7522};
        fake.config.new_dev_cb(&other);
        s.poll(2);
        assert(!fake.dev);
        fake.config.new_dev_cb(&fake.desc);
        s.poll(3);
        assert(fake.command == "PING\n");
        fake.receive("PO");
        s.poll(4);
        fake.receive("NG BW16_POC=0.8.1\r\n");
        s.poll(5);
        assert(fake.command == "INFO\n");
        fake.receive("INFO BW16_POC=0.8.1\n");
        s.poll(6);
        assert(s.state() == State::Connected);
        cdc_acm_host_dev_event_data_t gone{CDC_ACM_HOST_DEVICE_DISCONNECTED};
        fake.callbacks.event_cb(&gone, fake.callbacks.user_arg);
        fake.config.new_dev_cb(&fake.desc);
        s.poll(7);
        assert(!fake.dev && s.state() == State::Waiting);
        s.poll(8);
        assert(fake.dev);
        s.stop();
        assert(!fake.host && !fake.stream && !fake.worker && !fake.dev && !fake.cdc);
        assert(boardUsbOwner().current() == Role::Free);
    }
#ifdef BW16_STANDALONE_DIAGNOSTIC
    assert(fake.rootStarts == 100);
#else
    assert(fake.rootStarts == 0);
#endif
    s.start(0);
    s.poll(1);
    fake.failure = FakeDriver::Uninstall;
    s.stop();
    assert(s.fault() == Fault::Transport && s.state() == State::Error);
    assert(boardUsbOwner().current() == Role::Recovery && !boardUsbOwner().claim(Role::Host));
    puts("Production CH340 adapter passed with fake SDK (100 cycles, faults, recovery)");
}
