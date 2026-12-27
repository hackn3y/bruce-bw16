#include "gauge.h"
#include <soc/soc_caps.h>

#if defined(GAUGE_BQ27220)
#include <bq27220.h>

#if defined(BW16_USB_POC) && BW16_USB_POC
#include "bench_gauge.h"
static bool gaugeWord(uint8_t reg, uint16_t &value, uint16_t limit = UINT16_MAX) {
    return BenchGauge::read(Wire, BQ27220_I2C_ADDRESS, reg, value, limit);
}
#else
static BQ27220 gauge;
#endif
#elif defined(ANALOG_BAT_PIN)
#include <Arduino.h>

#ifndef ANALOG_BAT_MULTIPLIER
#define ANALOG_BAT_MULTIPLIER 2.0f
#endif
#ifndef ANALOG_BAT_MIN_MV
#define ANALOG_BAT_MIN_MV 3300
#endif
#ifndef ANALOG_BAT_MAX_MV
#define ANALOG_BAT_MAX_MV 4100
#endif

static int8_t analogPin = ANALOG_BAT_PIN;
static float analogMultiplier = ANALOG_BAT_MULTIPLIER;
static uint16_t analogMinMv = ANALOG_BAT_MIN_MV;
static uint16_t analogMaxMv = ANALOG_BAT_MAX_MV;
static bool analogReady = false;

static void analogSetup() {
    if (analogReady || analogPin < 0) return;
    pinMode(analogPin, INPUT);
    analogReady = true;
}

static float analogMv() { return (float)analogReadMilliVolts(analogPin) * analogMultiplier; }
#endif
#if !defined(GAUGE_BQ27220) && SOC_USB_SERIAL_JTAG_SUPPORTED
#include <driver/usb_serial_jtag.h>
#endif

bool hal_gauge_init(const DeviceGauge &cfg) {
#if defined(GAUGE_BQ27220)
#if defined(BW16_USB_POC) && BW16_USB_POC
    // Bench validation only reads the gauge. Preserve its stored capacity.
    (void)cfg;
#else
    if (cfg.design_capacity_mah == 0) return true; // don't do anything
    if (gauge.getDesignCap() != cfg.design_capacity_mah) gauge.setDesignCap(cfg.design_capacity_mah);
#endif
    return true;
#elif defined(ANALOG_BAT_PIN)
    if (cfg.analog_pin >= 0) analogPin = cfg.analog_pin;
    if (cfg.analog_multiplier > 0) analogMultiplier = cfg.analog_multiplier;
    if (cfg.analog_min_mv > 0) analogMinMv = cfg.analog_min_mv;
    if (cfg.analog_max_mv > 0) analogMaxMv = cfg.analog_max_mv;
    analogReady = false;
    analogSetup();
    return true;
#else
    (void)cfg;
    return false;
#endif
}

int hal_gauge_get_percent() {
#if defined(GAUGE_BQ27220)
#if defined(BW16_USB_POC) && BW16_USB_POC
    uint16_t percent;
    return gaugeWord(BQ27220_COMMAND_STATE_CHARGE, percent, 100) ? int(percent) : -1;
#else
    int percent = gauge.getChargePcnt();
    if (percent == 65535) return -1;
    return (percent < 0) ? 0 : (percent >= 100) ? 100 : percent;
#endif
#elif defined(ANALOG_BAT_PIN)
    analogSetup();
    if (analogPin < 0 || analogMaxMv <= analogMinMv) return -1;
    float voltage = analogMv();
    int percent = (int)(((voltage - analogMinMv) / (float)(analogMaxMv - analogMinMv)) * 100.0f);
    return (percent < 0) ? 0 : (percent > 100) ? 100 : percent;
#else
    return -1;
#endif
}

bool hal_gauge_is_charging() {
#if defined(GAUGE_BQ27220)
#if defined(BW16_USB_POC) && BW16_USB_POC
    uint16_t status;
    return gaugeWord(BQ27220_COMMAND_BATTERY_ST, status, 65534) && !(status & 1);
#else
    return gauge.getIsCharging();
#endif
#else
    bool charging = false;
#if SOC_USB_SERIAL_JTAG_SUPPORTED
    charging = usb_serial_jtag_is_connected();
#endif
#ifdef ANALOG_BAT_PIN
    // No charge-status signal: infer the charger from the divider voltage.
    const float CHARGER_MV = 4220.0f; // no resting LiPo reads above this
    const float STEP_MV = 100.0f;     // plug/unplug step vs the running average
    static bool plugged = false;
    static float avg = 0;
    static uint8_t falling = 0;
    static unsigned long last = 0;
    analogSetup();
    const unsigned long now = millis();
    // Callers poll every few seconds; sampling faster only adds ADC noise.
    if (analogPin >= 0 && (last == 0 || now - last >= 2000)) {
        last = now;
        float mv = 0;
        for (int i = 0; i < 8; ++i) mv += analogMv();
        mv /= 8;
        if (avg == 0) avg = mv;
        const float d = mv - avg;
        if (mv > CHARGER_MV || d > STEP_MV) {
            plugged = true;
            falling = 0;
        } else if (d < -STEP_MV) {
            plugged = false;
        } else if (plugged) {
            // A charger never lets the cell sag steadily; ~16s of decline means it is gone.
            if (d < -8.0f) {
                if (++falling >= 8) plugged = false;
            } else if (d > 0) {
                falling = 0;
            }
        }
        avg += (mv - avg) / 4;
    }
    charging = charging || plugged;
#endif
    return charging;
#endif
}

bool hal_gauge_has_info() {
#if defined(GAUGE_BQ27220)
    return true;
#else
    return false;
#endif
}

bool hal_gauge_get_info(DeviceGaugeInfo &out) {
#if defined(GAUGE_BQ27220)
#if defined(BW16_USB_POC) && BW16_USB_POC
    // Commit only complete readings. 0xffff is valid for signed -1 mA
    // and for unavailable time-to-empty, but not for capacity or voltage.
    uint16_t remain, full, design, status, target, charge, time, power, volts, raw, current, avg, rawCurrent;
    if (!gaugeWord(BQ27220_COMMAND_REMAIN_CAPACITY, remain, 65534) ||
        !gaugeWord(BQ27220_COMMAND_FCHG_CAPACITY, full, 65534) || !full ||
        !gaugeWord(BQ27220_COMMAND_DESIGN_CAPACITY, design, 65534) || !design ||
        !gaugeWord(BQ27220_COMMAND_BATTERY_ST, status, 65534) ||
        !gaugeWord(BQ27220_COMMAND_CHARGING_VOLT, target, 5000) ||
        !gaugeWord(BQ27220_COMMAND_CHARGING_CURR, charge, 65534) ||
        !gaugeWord(BQ27220_COMMAND_TTE, time) ||
        !gaugeWord(BQ27220_COMMAND_AVG_PWR, power) ||
        !gaugeWord(BQ27220_COMMAND_VOLT, volts, 5000) || !volts ||
        !gaugeWord(BQ27220_COMMAND_RAW_VOLT, raw, 5000) ||
        !gaugeWord(BQ27220_COMMAND_CURR, current) ||
        !gaugeWord(BQ27220_COMMAND_AVG_CURR, avg) ||
        !gaugeWord(BQ27220_COMMAND_RAW_CURR, rawCurrent)) return false;
    out.remain_cap_mah = remain;
    out.full_cap_mah = full;
    out.design_cap_mah = design;
    out.charging = !(status & 1);
    out.charging_mv = target;
    out.charging_ma = charge;
    out.time_to_empty_min = time;
    out.avg_power_mw = int16_t(power);
    out.volt_mv = volts;
    out.volt_raw_mv = raw;
    out.curr_instant_ma = int16_t(current);
    out.curr_average_ma = int16_t(avg);
    out.curr_raw_ma = int16_t(rawCurrent);
#else
    out.remain_cap_mah = gauge.getRemainCap();
    out.full_cap_mah = gauge.getFullChargeCap();
    out.design_cap_mah = gauge.getDesignCap();
    out.charging = gauge.getIsCharging();
    out.charging_mv = gauge.getVolt(VOLT_MODE::VOLT_CHARGING);
    out.charging_ma = gauge.getCurr(CURR_MODE::CURR_CHARGING);
    out.time_to_empty_min = gauge.getTimeToEmpty();
    out.avg_power_mw = gauge.getAvgPower();
    out.volt_mv = gauge.getVolt(VOLT_MODE::VOLT);
    out.volt_raw_mv = gauge.getVolt(VOLT_MODE::VOLT_RWA);
    out.curr_instant_ma = gauge.getCurr(CURR_MODE::CURR_INSTANT);
    out.curr_average_ma = gauge.getCurr(CURR_MODE::CURR_AVERAGE);
    out.curr_raw_ma = gauge.getCurr(CURR_MODE::CURR_RAW);
#endif
    return true;
#else
    (void)out;
    return false;
#endif
}
