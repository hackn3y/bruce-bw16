#include "usb_session.h"
#include <string.h>

void Bw16Session::release(State next, Fault reason) {
    if (current == State::Scanning) awaitingFence = true;
    current = State::Disconnecting;
    if (opening) io.close();
    opening = false;
    if (active && next == State::Waiting && !io.healthy()) {
        next = State::Error;
        reason = Fault::Transport;
    }
    if (active && next != State::Waiting) {
        io.end();
        if (!io.healthy()) {
            next = State::Error;
            reason = Fault::Transport;
        }
        active = false;
    }
    output = nullptr;
    limit = completed = 0;
    bw16SerialParserInit(&parser);
    failure = reason;
    current = next;
}

void Bw16Session::stop() { release(State::Disabled, Fault::None); }

void Bw16Session::start(uint32_t now) {
    stop();
    current = State::Initializing;
    since = now;
}

bool Bw16Session::scan(uint32_t now, Bw16SerialNet *out, size_t capacity, Band band) {
    if (band != Band::Five && band != Band::TwoFour && band != Band::Dual) return false;
    if (current != State::Connected || !out || !capacity) return false;
    // Process pending bytes as idle traffic before accepting a new request.
    // Never let an already queued SCAN_BEGIN become part of this scan.
    for (unsigned reads = 0; ; ++reads) {
        uint8_t idle[128];
        int n = io.read(idle, sizeof(idle));
        if (n < 0 || n > (int)sizeof(idle)) {
            release(State::Error, Fault::Transport);
            return false;
        }
        if (!n && !parser.length) break;
        if (!n || reads == 32) {
            release(State::Error, Fault::Protocol);
            return false;
        }
        for (int i = 0; i < n; ++i) {
            bw16SerialParserFeed(&parser, idle+i, 1, nullptr, 0);
            consume(now);
            if (current != State::Connected) return false;
        }
    }
    bw16SerialParserInit(&parser);
    completed = 0;
    output = out;
    limit = capacity;
    phase = Phase::Begin;
    current = State::Scanning;
    since = now;
    requested = band;
    if (io.send(band == Band::Five ? "SCAN 5\n" : band == Band::TwoFour ? "SCAN 24\n" : "SCAN DUAL\n")) return true;
    release(State::Error, Fault::Transport);
    return false;
}

void Bw16Session::consume(uint32_t now) {
    using E = Bw16Event;
    if (parser.event == E::None) return;
    if (current == State::Connecting) {
        // v0.8.1 runs SCAN synchronously before reading the next PING.
        // Discard the abandoned response through that ordered command boundary.
        if (phase == Phase::Pong && awaitingFence && parser.event != E::Pong) return;
        if (phase == Phase::Pong && parser.event == E::Pong && !strcmp(parser.line, "PONG BW16_POC=0.8.1")) {
            awaitingFence = false;
            phase = Phase::Info;
            since = now;
            if (!io.send("INFO\n")) release(State::Error, Fault::Transport);
            return;
        }
        if (phase == Phase::Info && parser.event == E::Info && !strcmp(parser.line, "INFO BW16_POC=0.8.1")) {
            current = State::Connected;
            return;
        }
    } else if (current == State::Scanning) {
        if (phase == Phase::Begin && parser.event == E::Begin && parser.band == static_cast<int>(requested)) {
            phase = Phase::Records;
            return;
        }
        if (phase == Phase::Records) {
            if (parser.event == E::Net) {
                if (parser.dropped) return release(State::Error, Fault::Capacity);
                const bool five = output[parser.networks-1].channel >= 36;
                if (requested == Band::Dual || five == (requested == Band::Five)) return;
            }
            if (parser.event == E::End && parser.end_count == parser.networks) {
                completed = parser.networks;
                output = nullptr;
                limit = 0;
                current = State::Connected;
                return;
            }
        }
    }
    release(State::Error, Fault::Protocol);
}

void Bw16Session::poll(uint32_t now) {
    if (current == State::Disabled || current == State::Error || current == State::Disconnecting) return;
    if (current == State::Initializing) {
        active = true; // end() also cleans up a partially failed begin()
        if (!io.begin()) return release(State::Error, Fault::Transport);
        current = State::Waiting;
        since = now;
    }
    if (!io.healthy()) return release(State::Error, Fault::Transport);
    bool attached = io.present(0x1A86, 0x7523);
    if (current != State::Waiting && !attached) {
        since = now;
        return release(State::Waiting, Fault::Removed);
    }
    uint32_t timeout = current == State::Scanning ? 20000u : current == State::Waiting ? 10000u : 3000u;
    if (current == State::Connecting && phase == Phase::Pong && awaitingFence) timeout = 20000u;
    if (current != State::Connected && now - since >= timeout) return release(State::Error, Fault::Timeout);
    if (current == State::Waiting) {
        if (!attached) return;
        failure = Fault::None;
        current = State::Connecting;
        phase = Phase::Open;
        since = now;
        opening = true;
    }
    if (current == State::Connecting && phase == Phase::Open) {
        auto result = io.open();
        if (result == Bw16Transport::Result::Pending) return;
        if (result != Bw16Transport::Result::Ready || !io.configure(115200, 8, 'N', 1) ||
            !io.send("PING\n")) return release(State::Error, Fault::Transport);
        phase = Phase::Pong;
        since = now;
        return;
    }
    uint8_t buffer[128];
    int n = io.read(buffer, sizeof(buffer));
    if (n < 0 || n > (int)sizeof(buffer)) return release(State::Error, Fault::Transport);
    // Bytes already received with PONG cannot answer the subsequent INFO.
    const bool awaitingPong = current == State::Connecting && phase == Phase::Pong;
    for (int i = 0; i < n; ++i) {
        bw16SerialParserFeed(&parser, buffer+i, 1, output, limit);
        if (awaitingPong && !awaitingFence && parser.event == Bw16Event::Info)
            return release(State::Error, Fault::Protocol);
        consume(now);
        if (current == State::Error) return;
    }
}
