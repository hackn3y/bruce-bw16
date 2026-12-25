#pragma once

#include <Arduino.h>
#include <stdint.h>

namespace BW16Scanner {

struct Frame {
    uint8_t kind = 0;
    uint8_t status = 0;
    uint16_t transaction = 0;
    uint8_t protocol = 0;
    uint16_t generation = 0;
    uint8_t payload[54] = {};
    uint8_t payloadLength = 0;
};

struct ScanStatus {
    uint8_t state = 0;
    uint16_t count = 0;
    uint16_t generation = 0;
};

struct NetworkRecord {
    String text;
    uint16_t generation = 0;
};

bool detect();
bool ping(String &response);
bool info(String &response);
bool startScan(uint8_t bandCommand);
bool status(ScanStatus &result);
bool count(uint16_t &networkCount, uint16_t &generation);
bool record(uint16_t index, uint16_t expectedGeneration, NetworkRecord &result);
bool recordRaw(uint16_t index, uint16_t expectedGeneration, uint8_t *payload,
               uint8_t &payloadLength, uint16_t &generation);
bool chunk(uint16_t offset, uint16_t expectedGeneration, uint8_t *data,
           uint8_t &dataLength, uint16_t &generation);
bool compatible();
}
