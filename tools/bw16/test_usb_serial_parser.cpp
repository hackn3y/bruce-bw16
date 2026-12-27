#include "usb_serial_parser.h"

#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <string>

int main() {
    Bw16SerialParser parser;
    Bw16SerialNet networks[4];
    bw16SerialParserInit(&parser);
    const char *input =
        "PONG BW16_POC=0.8.1\r\n"
        "INFO BW16_POC=0.8.1\r\n"
        "SCAN_BEGIN 5\r\n"
        "SCAN_DIAG api_result=0\r\n"
        "NET 02:00:00:00:00:14 161 -54 WPA2_AES 5 V2lmaQ==\r\n"
        "END_SCAN 1\r\n";
    bw16SerialParserFeed(&parser, (const uint8_t *)input, strlen(input), networks, 4);
    assert(parser.networks == 1);
    assert(parser.malformed == 0);
    assert(strcmp(networks[0].bssid, "02:00:00:00:00:14") == 0);
    assert(networks[0].channel == 161);
    assert(networks[0].rssi == -54);
    assert(strcmp(networks[0].ssid_b64, "V2lmaQ==") == 0);
    assert(parser.saw_ping == 1);
    assert(parser.saw_info == 1);
    assert(parser.saw_scan_begin == 1);
    assert(parser.saw_end_scan == 1);

    Bw16SerialParser fragmented;
    bw16SerialParserInit(&fragmented);
    const char *p1 = "NET 02:00:00:00:00:10 6 -50 WPA2_AES ";
    const char *p2 = "24 V2lmaQ==\n";
    bw16SerialParserFeed(&fragmented, (const uint8_t *)p1, strlen(p1), networks, 4);
    bw16SerialParserFeed(&fragmented, (const uint8_t *)p2, strlen(p2), networks, 4);
    assert(fragmented.networks == 1);

    // A valid-looking suffix of an oversized line is still part of that line.
    char oversized[sizeof(parser.line)];
    memset(oversized, 'X', sizeof(oversized));
    bw16SerialParserInit(&parser);
    bw16SerialParserFeed(&parser, (const uint8_t *)oversized, sizeof(oversized), networks, 4);
    const char *tail = "END_SCAN 99\r\nPONG recovered\n";
    bw16SerialParserFeed(&parser, (const uint8_t *)tail, strlen(tail), networks, 4);
    assert(parser.malformed == 1);
    assert(parser.saw_end_scan == 0);
    assert(parser.saw_ping == 1);
    bw16SerialParserInit(&parser);
    auto feed = [&](const std::string &s) {
        bw16SerialParserFeed(&parser, (const uint8_t *)s.data(), s.size(), networks, 4);
    };
    const std::string prefix = "NET 02:00:00:00:00:14 36 -54 OPEN 5 ";
    for (auto bad : {"!AAA", "A", "AA=A", "AAAA====", "AB==", "AAA= extra"}) feed(prefix + bad + "\n");
    feed(prefix + std::string(44, 'A') + "\n"); // 33 bytes
    feed("NET 02:00:00:00:00:1Z 36 -54 OPEN 5 \n");
    feed("NET 04-42-1A-5E-7C-14 36 -54 OPEN 5 \n");
    for (auto fields : {"0 -54", "37 -54", "200 -54", "36 5", "36 -128", "36 999999999999", "36 -54x"})
        feed(std::string("NET 02:00:00:00:00:14 ") + fields + " OPEN 5 \n");
    assert(parser.malformed == 16 && parser.networks == 0);
    feed(prefix + "\r\n");
    feed(prefix + std::string(42, 'A') + "==\n");
    feed(prefix + std::string(43, 'A') + "=\n");
    feed("NET 02:00:00:00:00:15 36 -55 OPEN 5 " + std::string(43, 'A') + "=\n");
    feed(prefix + "V2lmaQ==\n");
    assert(parser.networks == 4 && parser.dropped == 1 && parser.malformed == 16);
    assert(!networks[0].ssid_b64[0] && strlen(networks[1].ssid_b64) == 44);
    assert(!strcmp(networks[2].ssid_b64, networks[3].ssid_b64));
    assert(strcmp(networks[2].bssid, networks[3].bssid));
    puts("USB serial parser production tests passed");
    return 0;
}
