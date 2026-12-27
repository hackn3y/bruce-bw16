#pragma once
#include <cassert>
#include <cstdint>

struct TwoWire {
    enum Fault { None, Nack, Short, Empty, AllOnes, BadPercent };
    unsigned reg = 0, index = 0, attempts = 0;
    unsigned failReg = 0, remaining = 0;
    Fault fault = None;
    bool fail = false;
    void beginTransmission(uint8_t address) { assert(address == 0x55); }
    int write(uint8_t command) {
        reg = command;
        fail = reg == failReg && remaining;
        if (fail) --remaining;
        ++attempts;
        return 1;
    }
    int endTransmission(bool stop) { assert(stop); return fail && fault == Nack ? 2 : 0; }
    int requestFrom(uint8_t addr, int n) {
        assert(addr == 0x55 && n == 2);
        index = 0;
        return fail && fault == Short ? 1 : 2;
    }
    int available() { return 2; }
    int read() {
        if (fail && fault == Empty) return -1;
        int word = reg == 0x2c ? 98 : reg == 0x08 ? 4210 : reg == 0x10 ? 1274 :
                   reg == 0x0c || reg == 0x16 ? 65535 : 1300;
        if (fail && fault == AllOnes) word = 65535;
        if (fail && fault == BadPercent) word = 101;
        return (word >> (8 * index++)) & 255;
    }
};
extern TwoWire Wire;
