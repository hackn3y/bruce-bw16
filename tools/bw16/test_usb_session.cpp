#include "mock_usb_transport.h"
#include <cstdio>
#include <cstring>
using State = Bw16Session::State;
using Fault = Bw16Session::Fault;

static void drain(Bw16Session &s, MockUsb &usb, uint32_t start = 100) {
    for (int i = 0; i < 1024 && !usb.rx.empty(); ++i) s.poll(start+i);
    assert(usb.rx.empty());
}

static void connectSession(Bw16Session &s, MockUsb &usb) {
    usb.sent.clear();
    s.start(0);
    assert(s.state() == State::Initializing);
    s.poll(1);
    drain(s, usb);
    assert(s.state() == State::Connected && usb.sent == "PING\nINFO\n");
}

int main() {
    for (auto band : {Bw16Session::Band::TwoFour, Bw16Session::Band::Dual}) {
        MockUsb transport;
        Bw16Session session(transport);
        connectSession(session, transport);
        bool dual = band == Bw16Session::Band::Dual;
        transport.chunk = 1;
        transport.reply = dual ? "SCAN_BEGIN DUAL\n" : "SCAN_BEGIN 24\n";
        transport.reply += "NET 02:00:00:00:00:01 6 -50 OPEN 24 \n";
        if (dual) transport.reply += "NET 02:00:00:00:00:02 36 -50 OPEN 5 \nEND_SCAN 2\n";
        else transport.reply += "END_SCAN 1\n";
        Bw16SerialNet nets[2]{};
        assert(session.scan(100, nets, 2, band));
        assert(transport.sent == (dual ? "PING\nINFO\nSCAN DUAL\n" : "PING\nINFO\nSCAN 24\n"));
        drain(session, transport);
        assert(session.state() == State::Connected && session.count() == (dual ? 2 : 1));
        transport.reply = dual ? "SCAN_BEGIN bogus\n" : "SCAN_BEGIN 5\n";
        assert(session.scan(500, nets, 2, band));
        drain(session, transport, 500);
        assert(session.fault() == Fault::Protocol);
    }
    MockUsb usb;
    Bw16SerialNet out[2]{};
    {
        Bw16Session s(usb);
        s.poll(0);
        assert(s.state() == State::Disabled && !usb.running);
        usb.pid = 0x7522;
        s.start(0);
        s.poll(0);
        assert(s.state() == State::Waiting && !usb.pending);
        s.poll(10000);
        assert(s.fault() == Fault::Timeout && !usb.running);
        usb.pid = 0x7523;
        usb.result = Bw16Transport::Result::Pending;
        s.start(0);
        s.poll(0);
        s.poll(3000);
        assert(s.fault() == Fault::Timeout && !usb.pending);
        usb.result = Bw16Transport::Result::Ready;
        usb.respond = false;
        s.start(UINT32_MAX-10);
        s.poll(UINT32_MAX-10);
        usb.rx = "PON";
        s.poll(1);
        s.poll(3000);
        assert(s.fault() == Fault::Timeout);
        s.start(0);
        s.poll(0);
        usb.rx = "PONG BW16_POC=0.8.1\nINFO BW16_POC=0.8.1\n";
        s.poll(10);
        assert(s.fault() == Fault::Protocol);
        s.start(0);
        s.poll(0);
        usb.rx = "PONG BW16_POC=0.8.1\n";
        s.poll(1);
        s.poll(3001);
        assert(s.fault() == Fault::Timeout);
        usb.respond = true;
        usb.failConfig = true;
        s.start(0);
        s.poll(0);
        assert(s.fault() == Fault::Transport && !usb.running);
        usb.failConfig = false;
        usb.chunk = 1;
        for (int n = 0; n < 50; ++n) {
            connectSession(s, usb);
            for (int i = 0; i < 3; ++i) {
                assert(s.scan(100, out, 2));
                assert(!s.scan(100, out, 2));
                drain(s, usb);
                assert(s.state() == State::Connected && s.count() == 1 && out[0].channel == 161);
                assert(!strcmp(out[0].ssid_b64, "V2lmaQ=="));
            }
            s.stop();
            s.stop();
        }
        connectSession(s, usb);
        assert(s.scan(100, out, 2));
        s.poll(101);
        usb.attached = false;
        s.poll(102);
        assert(s.state() == State::Waiting && s.fault() == Fault::Removed && !usb.pending && !s.count());
        usb.attached = true;
        s.poll(103);
        for (int i = 104; i < 200; ++i) s.poll(i);
        assert(s.state() == State::Connected);
        assert(s.scan(200, out, 2));
        s.cancel();
        assert(!usb.running && s.state() == State::Disabled);
        // v0.8.1 can finish its cancelled scan long after the bridge reopens.
        usb.respond = false;
        s.start(201);
        s.poll(202);
        usb.rx = usb.reply;
        for (int i = 0; i < 128; ++i) s.poll(15000 + i);
        assert(s.state() == State::Connecting && !s.count());
        assert(!s.scan(15200, out, 2));
        usb.respond = true;
        usb.chunk = 128;
        usb.rx = "END_SCAN 1\nPONG BW16_POC=0.8.1\r\n";
        s.poll(15201);
        s.poll(15202);
        assert(s.state() == State::Connected && !s.count());
        usb.reply = "SCAN_BEGIN 5\nEND_SCAN 0\n";
        assert(s.scan(15203, out, 2));
        s.poll(15204);
        assert(s.state() == State::Connected && !s.count());
        // An unsolicited complete response in idle state is a protocol error.
        usb.rx = usb.reply;
        s.poll(15205);
        assert(s.fault() == Fault::Protocol && !s.count());
        connectSession(s, usb);
        usb.rx = "SCAN_BEGIN 5\nEND_SCAN 0\n";
        assert(!s.scan(200, out, 2));
        assert(s.fault() == Fault::Protocol && usb.sent == "PING\nINFO\n");
        connectSession(s, usb);
        usb.rx = "SCAN_BE";
        assert(!s.scan(200, out, 2) && s.fault() == Fault::Protocol);
        for (auto bad : {"END_SCAN 0\n", "SCAN_BEGIN 24\n", "SCAN_BEGIN 5\nEND_SCAN 1\n",
                         "SCAN_BEGIN 5\nNET bad\n", "ERROR scan_timeout\n",
                         "SCAN_BEGIN 5\nNET 11:22:33:44:55:66 6 -20 OPEN 24 \nEND_SCAN 1\n"}) {
            connectSession(s, usb);
            usb.reply = bad;
            assert(s.scan(100, out, 2));
            drain(s, usb);
            assert(s.fault() == Fault::Protocol && !s.count() && !usb.running);
        }
        connectSession(s, usb);
        usb.reply = "SCAN_BEGIN 5\nNET 11:22:33:44:55:66 36 -20 OPEN 5 \n";
        assert(s.scan(100, out, 2));
        drain(s, usb);
        s.poll(20099);
        assert(s.state() == State::Scanning && !s.count());
        s.poll(20100);
        assert(s.fault() == Fault::Timeout && !s.count());
        connectSession(s, usb);
        usb.reply += "NET 11:22:33:44:55:67 36 -20 OPEN 5 \nEND_SCAN 2\n";
        assert(s.scan(100, out, 1));
        drain(s, usb);
        assert(s.fault() == Fault::Capacity && !s.count());
        connectSession(s, usb);
        assert(s.scan(100, out, 2));
        drain(s, usb);
        assert(s.count() == 2 && !out[0].ssid_b64[0] && strcmp(out[0].bssid, out[1].bssid));
        usb.failRead = true;
        s.poll(300);
        assert(s.fault() == Fault::Transport);
        usb.failRead = false;
        connectSession(s, usb);
        usb.driverFault = true;
        s.poll(300);
        assert(s.fault() == Fault::Transport && !usb.running);
        usb.driverFault = false;
        connectSession(s, usb);
    }
    assert(!usb.running && !usb.pending && usb.starts == usb.ends);
    puts("USB session tests passed (50 cycles, 150 repeated fragmented scans plus fault cases)");
}
