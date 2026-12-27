#pragma once
#include "usb_serial_parser.h"

// Poll from one dedicated owner task. read() never waits. open() may be
// polled until ready. Driver setup, TX and shutdown may wait for bounded I/O.
// close() must abort pending operations and discard queued input.
struct Bw16Transport {
    enum class Result { Pending, Ready, Failed };
    virtual bool begin() = 0;
    virtual bool healthy() const { return true; } // asynchronous driver faults
    virtual bool present(uint16_t vid, uint16_t pid) = 0;
    virtual Result open() = 0;
    virtual bool configure(uint32_t baud, unsigned bits, char parity, unsigned stops) = 0;
    virtual bool send(const char *command) = 0; // accept entire command or fail
    virtual int read(uint8_t *buffer, size_t capacity) = 0; // 0 idle, negative error
    virtual void close() = 0;
    virtual void end() = 0;
    virtual ~Bw16Transport() = default;
};

class Bw16Session {
public:
    enum class State { Disabled, Initializing, Waiting, Connecting, Connected, Scanning, Disconnecting, Error };
    enum class Fault { None, Timeout, Transport, Protocol, Removed, Capacity };
    explicit Bw16Session(Bw16Transport &transport) : io(transport) {}
    ~Bw16Session() { stop(); }
    Bw16Session(const Bw16Session &) = delete;
    Bw16Session &operator=(const Bw16Session &) = delete;

    void start(uint32_t now);
    void poll(uint32_t now);
    enum class Band { Dual = 0, Five = 5, TwoFour = 24 };
    bool scan(uint32_t now, Bw16SerialNet *out, size_t capacity, Band band = Band::Five);
    void cancel() { stop(); }
    void stop();
    State state() const { return current; }
    Fault fault() const { return failure; }
    size_t count() const { return completed; }

private:
    enum class Phase { Open, Pong, Info, Begin, Records };
    Bw16Transport &io;
    State current = State::Disabled;
    Fault failure = Fault::None;
    Band requested = Band::Five;
    Phase phase = Phase::Open;
    Bw16SerialParser parser{};
    Bw16SerialNet *output = nullptr;
    size_t limit = 0, completed = 0;
    uint32_t since = 0;
    bool active = false, opening = false;
    bool awaitingFence = false;
    void release(State next, Fault reason);
    void consume(uint32_t now);
};
