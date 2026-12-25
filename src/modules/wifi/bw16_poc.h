#pragma once

#include <Arduino.h>
#include <vector>

namespace BW16POC {

struct ScanResult {
    String ssid;
    String bssid;
    int8_t rssi;
    uint8_t channel;
    String security;
};

bool begin(int rx = -1, int tx = -1, uint32_t baud = 115200);
void end();
bool isActive();
bool ping(String &firmware);
bool scan(uint8_t band, std::vector<ScanResult> &results, String &error);

} // namespace BW16POC
