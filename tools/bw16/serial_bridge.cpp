#include "usb_session.h"

// Single-session synchronous bridge. Python owns the actual serial handle.
// No network records cross the boundary.
namespace {
struct Serial : Bw16Transport {
    int (*call)(int, void *, int) = nullptr;
    bool begin() override { return true; }
    bool present(uint16_t vid, uint16_t pid) override {
        return vid == 0x1a86 && pid == 0x7523 && call(0, nullptr, 0) == 1;
    }
    Result open() override { return call(1, nullptr, 0) == 1 ? Result::Ready : Result::Failed; }
    bool configure(uint32_t baud, unsigned bits, char parity, unsigned stops) override {
        return baud == 115200 && bits == 8 && parity == 'N' && stops == 1;
    }
    bool send(const char *s) override { return call(2, const_cast<char *>(s), 0) == 1; }
    int read(uint8_t *p, size_t n) override { return call(3, p, int(n)); }
    void close() override { call(4, nullptr, 0); }
    void end() override {}
} port;
Bw16Session session(port);
Bw16SerialNet records[256];
}
extern "C" {
void setup_port(int (*callback)(int, void *, int)) { port.call = callback; }
void start_session(uint32_t now) { session.start(now); }
void cancel_session() { session.cancel(); }
int scan_band(uint32_t now, int band) {
    return session.scan(now, records, 256, static_cast<Bw16Session::Band>(band));
}
int poll_session(uint32_t now) { session.poll(now); return int(session.state()); }
int fault_code() { return int(session.fault()); }
int result_count() { return int(session.count()); }
}
