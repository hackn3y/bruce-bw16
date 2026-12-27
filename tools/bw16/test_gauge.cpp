#include <Wire.h>
#include "../../src/hal/power/gauge.h"
#include <cstdio>
#include <initializer_list>
TwoWire Wire;

int main() {
    DeviceGaugeInfo info;
    assert(hal_gauge_init(DeviceGauge{}) && Wire.attempts == 0);
    assert(hal_gauge_get_info(info));
    assert(info.full_cap_mah == 1300 && info.remain_cap_mah == 1274 && info.volt_mv == 4210);
    assert(info.curr_instant_ma == -1 && info.time_to_empty_min == 65535);
    for (auto f : {TwoWire::Nack, TwoWire::Short, TwoWire::Empty, TwoWire::AllOnes, TwoWire::BadPercent}) {
        Wire.fault = f;
        Wire.failReg = 0x2c;
        Wire.remaining = 2;
        auto before = Wire.attempts;
        assert(hal_gauge_get_percent() == -1 && Wire.attempts == before + 2);
        Wire.remaining = 1;
        assert(hal_gauge_get_percent() == 98);
    }
    for (int reg : {0x12, 0x3c, 0x08, 0x0a, 0x30}) {
        Wire.fault = TwoWire::AllOnes;
        Wire.failReg = reg;
        Wire.remaining = 2;
        info.remain_cap_mah = 42;
        assert(!hal_gauge_get_info(info) && info.remain_cap_mah == 42);
        assert(hal_gauge_get_info(info) && info.remain_cap_mah == 1274);
    }
    puts("Bench gauge HAL passed: retries, invalid samples, signed data and recovery");
}
