#pragma once

#include <stddef.h>
#include <stdint.h>

struct Bw16SerialNet {
    char bssid[18];
    int channel;
    int rssi;
    char security[24];
    char band[8];
    char ssid_b64[48];
};

enum class Bw16Event { None, Pong, Info, Begin, Net, End, Error };

struct Bw16SerialParser {
    Bw16Event event;
    int band;
    int end_count;
    int dropped;
    char line[512];
    size_t length;
    bool discarding;
    int networks;
    int malformed;
    int saw_scan_begin;
    int saw_end_scan;
    int saw_ping;
    int saw_info;
};

void bw16SerialParserInit(Bw16SerialParser *parser);
void bw16SerialParserFeed(Bw16SerialParser *parser, const uint8_t *data, size_t length,
                          Bw16SerialNet *networks, size_t capacity);
