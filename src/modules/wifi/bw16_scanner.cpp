#include "bw16_scanner.h"

#include "core/bus_HAL.h"
#include <globals.h>

namespace BW16Scanner {

static constexpr uint8_t ADDRESS = 0x2A;
static constexpr uint8_t PROTOCOL_VERSION = 8;
static constexpr uint8_t PING = 0x01;
static constexpr uint8_t INFO = 0x02;
static constexpr uint8_t STATUS = 0x03;
static constexpr uint8_t SCAN_STATUS = 0x20;
static constexpr uint8_t COUNT = 0x21;
static constexpr uint8_t RECORD = 0x22;
static constexpr uint8_t CHUNK = 0x30;
static uint16_t nextTransaction = 1;

static bool transaction(uint8_t command, const uint8_t *arguments, uint8_t argumentCount,
                        uint8_t expectedKind, Frame &frame) {
    I2CLease lease = i2cLeaseBus(I2CBusId::Sys);
    if (!lease) return false;
    lease.setTimeOut(50);
    TwoWire *wire = lease.wire();
    if (wire == nullptr) return false;

    uint16_t tx = nextTransaction++;
    if (nextTransaction == 0) nextTransaction = 1;
    wire->beginTransmission(ADDRESS);
    wire->write(command);
    wire->write((uint8_t)(tx >> 8));
    wire->write((uint8_t)tx);
    for (uint8_t i = 0; i < argumentCount; i++) wire->write(arguments[i]);
    if (wire->endTransmission() != 0) return false;

    for (uint8_t attempt = 0; attempt < 10; attempt++) {
        delay(attempt == 0 ? 5 : 2);
        uint8_t buffer[64] = {};
        size_t received = wire->requestFrom((int)ADDRESS, (int)sizeof(buffer));
        size_t count = 0;
        while (wire->available() && count < sizeof(buffer)) buffer[count++] = (uint8_t)wire->read();
        if (received == 0 && count == 0) continue;
        if (count < 10 || buffer[0] != 0xA5 || buffer[1] != 0x5A) continue;
        if (buffer[2] != expectedKind || buffer[4] != PROTOCOL_VERSION) continue;
        if (buffer[5] != (uint8_t)(tx >> 8) || buffer[6] != (uint8_t)tx) continue;
        if (buffer[3] < 6 || buffer[3] > 60) continue;

        uint8_t length = buffer[3] - 6;
        if (length > 54) length = 54;
        frame.kind = buffer[2];
        frame.status = buffer[7];
        frame.transaction = tx;
        frame.protocol = buffer[4];
        frame.generation = ((uint16_t)buffer[8] << 8) | buffer[9];
        frame.payloadLength = length;
        memcpy(frame.payload, buffer + 10, length);
        return true;
    }
    return false;
}

bool detect() {
    I2CLease lease = i2cLeaseBus(I2CBusId::Sys);
    if (!lease) return false;
    lease.setTimeOut(50);
    return i2cProbe(lease, ADDRESS);
}

bool compatible() {
    String response;
    return ping(response);
}

static bool textTransaction(uint8_t command, uint8_t expectedKind, String &response) {
    Frame frame;
    if (!transaction(command, nullptr, 0, expectedKind, frame)) return false;
    response = "";
    for (uint8_t i = 0; i < frame.payloadLength; i++) response += (char)frame.payload[i];
    return true;
}

bool ping(String &response) { return textTransaction(PING, PING, response); }
bool info(String &response) { return textTransaction(INFO, INFO, response); }

bool startScan(uint8_t bandCommand) {
    Frame frame;
    if (!transaction(bandCommand, nullptr, 0, SCAN_STATUS, frame) || frame.payloadLength < 1) return false;
    return frame.payload[0] == 1 || frame.payload[0] == 0;
}

bool status(ScanStatus &result) {
    Frame frame;
    if (!transaction(SCAN_STATUS, nullptr, 0, SCAN_STATUS, frame) || frame.payloadLength < 5) return false;
    result.state = frame.payload[0];
    result.count = ((uint16_t)frame.payload[1] << 8) | frame.payload[2];
    result.generation = ((uint16_t)frame.payload[3] << 8) | frame.payload[4];
    return true;
}

bool count(uint16_t &networkCount, uint16_t &generation) {
    Frame frame;
    if (!transaction(COUNT, nullptr, 0, COUNT, frame) || frame.payloadLength < 4) return false;
    networkCount = ((uint16_t)frame.payload[0] << 8) | frame.payload[1];
    generation = ((uint16_t)frame.payload[2] << 8) | frame.payload[3];
    return true;
}

bool record(uint16_t index, uint16_t expectedGeneration, NetworkRecord &result) {
    uint8_t arguments[] = {(uint8_t)(index >> 8), (uint8_t)index};
    Frame frame;
    if (!transaction(RECORD, arguments, 2, RECORD, frame)) return false;
    if (frame.generation != expectedGeneration) return false;
    result.generation = frame.generation;
    if (frame.payloadLength < 14) return false;
    uint8_t ssidLength = frame.payload[13];
    if (ssidLength > 32 || frame.payloadLength < 14 + ssidLength) return false;
    char bssid[18];
    snprintf(bssid, sizeof(bssid), "%02X:%02X:%02X:%02X:%02X:%02X",
             frame.payload[0], frame.payload[1], frame.payload[2],
             frame.payload[3], frame.payload[4], frame.payload[5]);
    int16_t rssi = (int8_t)frame.payload[7];
    uint32_t security = ((uint32_t)frame.payload[8] << 24) |
                        ((uint32_t)frame.payload[9] << 16) |
                        ((uint32_t)frame.payload[10] << 8) | frame.payload[11];
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    String encoded;
    for (uint8_t i = 0; i < ssidLength; i += 3) {
        uint8_t b0 = frame.payload[14 + i];
        uint8_t b1 = i + 1 < ssidLength ? frame.payload[14 + i + 1] : 0;
        uint8_t b2 = i + 2 < ssidLength ? frame.payload[14 + i + 2] : 0;
        encoded += alphabet[b0 >> 2];
        encoded += alphabet[((b0 & 0x03) << 4) | (b1 >> 4)];
        encoded += i + 1 < ssidLength ? alphabet[((b1 & 0x0f) << 2) | (b2 >> 6)] : '=';
        encoded += i + 2 < ssidLength ? alphabet[b2 & 0x3f] : '=';
    }
    auto securityName = [security]() -> String {
        switch (security) {
            case 0: return "OPEN";
            case 0x00000001: return "WEP";
            case 0x00200004: return "WPA_AES";
            case 0x00200002: return "WPA_TKIP";
            case 0x00400004: return "WPA2-PSK";
            case 0x00400002: return "WPA2-PSK";
            case 0x00400006: return "WPA2-PSK";
            case 0x00600004: return "WPA/WPA2-PSK";
            case 0x00800004: return "WPA3-SAE";
            case 0x00C00004: return "WPA2/WPA3";
            default: return "UNKNOWN";
        }
    };
    result.text = String(bssid) + " " + String(frame.payload[6]) + " " + String(rssi) + " " +
                  securityName() + " " + String(frame.payload[12]) + " " + encoded;
    return true;
}

bool recordRaw(uint16_t index, uint16_t expectedGeneration, uint8_t *payload,
               uint8_t &payloadLength, uint16_t &generation) {
    uint8_t arguments[] = {(uint8_t)(index >> 8), (uint8_t)index};
    Frame frame;
    if (!transaction(RECORD, arguments, 2, RECORD, frame)) return false;
    if (frame.generation != expectedGeneration) return false;
    generation = frame.generation;
    payloadLength = frame.payloadLength;
    memcpy(payload, frame.payload, frame.payloadLength);
    return true;
}

bool chunk(uint16_t offset, uint16_t expectedGeneration, uint8_t *data,
           uint8_t &dataLength, uint16_t &generation) {
    uint8_t arguments[] = {(uint8_t)(offset >> 8), (uint8_t)offset};
    Frame frame;
    if (!transaction(CHUNK, arguments, 2, CHUNK, frame) || frame.payloadLength < 3) return false;
    if (frame.generation != expectedGeneration) return false;
    generation = frame.generation;
    uint8_t length = frame.payload[2];
    if (length > 51 || length > frame.payloadLength - 3) return false;
    dataLength = length;
    memcpy(data, frame.payload + 3, length);
    return true;
}

}
