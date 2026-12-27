// Desktop only. Link the real HAL compiled with the same bench and board flags.
#if defined(ESP_PLATFORM) || defined(ARDUINO) || defined(__XTENSA__)
#error Desktop test only
#endif
#include "../../src/hal/power/pmic.h"
#include <cassert>
#include <cstdio>

static int accesses;
static int readStub(uint8_t, uint8_t, uint8_t *, uint8_t) { return ++accesses; }
static int writeStub(uint8_t, uint8_t, uint8_t *, uint8_t) { return ++accesses; }

int main() {
    DevicePmic cfg{};
    assert(!hal_pmic_init(cfg));
    assert(!hal_pmic_init_via_callbacks(0x6b, readStub, writeStub));
    assert(hal_pmic_get_system_voltage_mv() == -1);
    assert(hal_pmic_get_charger_constant_curr_ma() == -1);
    assert(!hal_pmic_is_charging());
    assert(accesses == 0);
    puts("Desktop bench HAL passed: no PMIC transactions");
}
