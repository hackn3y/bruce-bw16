#pragma once
#include "usb_session.h"
#include <algorithm>
#include <cassert>
#include <string>

struct MockUsb : Bw16Transport {
    uint16_t vid = 0x1A86, pid = 0x7523;
    bool attached = true, respond = true, configured = false;
    bool driverFault = false;
    bool healthy() const override { return !driverFault; }
    bool running = false, pending = false, failRead = false, failConfig = false;
    unsigned starts = 0, ends = 0, closes = 0;
    size_t chunk = 128;
    Result result = Result::Ready;
    std::string rx, sent;
    std::string reply = "SCAN_BEGIN 5\r\nNET 02:00:00:00:00:14 161 -54 WPA2_AES 5 V2lmaQ==\r\nEND_SCAN 1\r\n";

    bool begin() override {
        assert(!running);
        ++starts;
        return running = true;
    }
    bool present(uint16_t v, uint16_t p) override { return attached && v == vid && p == pid; }
    Result open() override { pending = true; return result; }
    bool configure(uint32_t baud, unsigned bits, char parity, unsigned stops) override {
        assert(pending && baud == 115200 && bits == 8 && parity == 'N' && stops == 1);
        return configured = !failConfig;
    }
    bool send(const char *cmd) override {
        assert(configured);
        sent += cmd;
        if (!respond) return true;
        std::string request(cmd);
        if (request == "PING\n") rx += "PONG BW16_POC=0.8.1\r\n";
        else if (request == "INFO\n") rx += "INFO BW16_POC=0.8.1\r\n";
        else if (request == "SCAN 5\n" || request == "SCAN 24\n" || request == "SCAN DUAL\n") rx += reply;
        else return false;
        return true;
    }
    int read(uint8_t *out, size_t cap) override {
        if (failRead) return -1;
        size_t n = std::min(chunk, std::min(cap, rx.size()));
        std::copy_n(rx.begin(), n, out);
        rx.erase(0, n);
        return int(n);
    }
    void close() override {
        assert(pending);
        ++closes;
        pending = configured = false;
        rx.clear();
    }
    void end() override { assert(running && !pending); running = false; ++ends; }
};
