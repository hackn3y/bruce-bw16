#include "bw16_poc.h"

#include <HardwareSerial.h>
#include <globals.h>

namespace BW16POC {

static HardwareSerial bw16Serial(1);
static bool serialReady = false;
static int configuredRx = -1;
static int configuredTx = -1;

bool isActive() { return serialReady; }

static String readLine(uint32_t timeoutMs) {
    uint32_t start = millis();
    String line;
    while (millis() - start < timeoutMs) {
        while (bw16Serial.available()) {
            char c = (char)bw16Serial.read();
            if (c == '\r') continue;
            if (c == '\n') return line;
            if (line.length() < 512) line += c;
        }
        delay(2);
    }
    return String("");
}

static bool sendCommand(const String &command) {
    bw16Serial.flush();
    bw16Serial.println(command);
    return bw16Serial.availableForWrite() >= (command.length() + 2);
}

static bool base64Decode(const String &encoded, String &decoded) {
    uint32_t buffer = 0;
    int bits = 0;
    decoded = "";
    for (uint32_t i = 0; i < encoded.length(); i++) {
        char c = encoded.charAt(i);
        if (c == '=') break;
        int value = -1;
        if (c >= 'A' && c <= 'Z') value = c - 'A';
        else if (c >= 'a' && c <= 'z') value = c - 'a' + 26;
        else if (c >= '0' && c <= '9') value = c - '0' + 52;
        else if (c == '+') value = 62;
        else if (c == '/') value = 63;
        if (value < 0) return false;
        buffer = (buffer << 6) | value;
        bits += 6;
        if (bits >= 8) {
            bits -= 8;
            decoded += (char)((buffer >> bits) & 0xff);
            buffer &= (1u << bits) - 1;
        }
    }
    return true;
}

bool begin(int rx, int tx, uint32_t baud) {
    if (rx < 0) rx = bruceConfigPins.uart_bus.rx;
    if (tx < 0) tx = bruceConfigPins.uart_bus.tx;
    if (rx < 0 || tx < 0) return false;

    if (serialReady) end();
    bw16Serial.begin(baud, SERIAL_8N1, rx, tx);
    if (!bw16Serial) return false;
    bw16Serial.setTimeout(100);
    serialReady = true;
    configuredRx = rx;
    configuredTx = tx;
    return true;
}

void end() {
    if (serialReady) {
        bw16Serial.end();
        if (configuredRx >= 0) pinMode(configuredRx, INPUT);
        if (configuredTx >= 0) pinMode(configuredTx, INPUT);
    }
    serialReady = false;
    configuredRx = -1;
    configuredTx = -1;
}

bool ping(String &firmware) {
    if (!serialReady) return false;
    while (bw16Serial.available()) bw16Serial.read();
    if (!sendCommand("PING")) return false;
    String line = readLine(1500);
    if (!line.startsWith("PONG ")) return false;
    firmware = line.substring(5);
    return true;
}

bool scan(uint8_t band, std::vector<ScanResult> &results, String &error) {
    results.clear();
    if (!serialReady) {
        error = "UART not open";
        return false;
    }
    if (band != 24 && band != 5 && band != 0) {
        error = "invalid band";
        return false;
    }

    while (bw16Serial.available()) bw16Serial.read();
    String command = band == 24 ? "SCAN 24" : band == 5 ? "SCAN 5" : "SCAN DUAL";
    if (!sendCommand(command)) {
        error = "UART write failed";
        return false;
    }

    uint32_t start = millis();
    bool began = false;
    while (millis() - start < 20000) {
        String line = readLine(1000);
        if (line.length() == 0) continue;
        if (line.startsWith("SCAN_BEGIN ")) {
            began = true;
            continue;
        }
        if (line.startsWith("END_SCAN ")) {
            if (began) return true;
            error = "missing scan begin";
            return false;
        }
        if (line.startsWith("ERROR ")) {
            error = line.substring(6);
            return false;
        }
        if (!line.startsWith("NET ")) continue;

        // NET <bssid> <channel> <rssi> <security> <band> <ssid_b64>
        int p1 = line.indexOf(' ', 4);
        int p2 = line.indexOf(' ', p1 + 1);
        int p3 = line.indexOf(' ', p2 + 1);
        int p4 = line.indexOf(' ', p3 + 1);
        int p5 = line.indexOf(' ', p4 + 1);
        if (p1 < 0 || p2 < 0 || p3 < 0 || p4 < 0 || p5 < 0) continue;

        ScanResult result;
        result.bssid = line.substring(p1 + 1, p2);
        result.channel = (uint8_t)line.substring(p2 + 1, p3).toInt();
        result.rssi = (int8_t)line.substring(p3 + 1, p4).toInt();
        result.security = line.substring(p4 + 1, p5);
        String ssidB64 = line.substring(p5 + 1);
        if (!base64Decode(ssidB64, result.ssid)) continue;
        results.push_back(result);
    }
    error = "scan timeout";
    return false;
}

} // namespace BW16POC
