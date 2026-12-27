#include "usb_serial_parser.h"
#include <string.h>
#include <ctype.h>

void bw16SerialParserInit(Bw16SerialParser *p) { *p = {}; }

static bool number(const char *s, int &value) {
    bool negative = *s == '-';
    if (negative) ++s;
    if (!*s || strlen(s) > 3) return false;
    value = 0;
    while (*s) {
        if (*s < '0' || *s > '9') return false;
        value = value * 10 + (*s++ - '0');
    }
    if (negative) value = -value;
    return true;
}

static bool validSsid(const char *s) {
    const char *alphabet = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    size_t n = strlen(s);
    if (!n) return true;
    if (n > 44 || n % 4) return false;
    size_t pad = (s[n-1] == '=') + (s[n-2] == '=');
    if (n * 3 / 4 - pad > 32 || (pad && s[n-1] != '=')) return false;
    int last = 0;
    for (size_t i = 0; i < n-pad; ++i) {
        const char *digit = strchr(alphabet, s[i]);
        if (!digit) return false;
        last = int(digit - alphabet);
    }
    return !(last & (pad == 2 ? 15 : pad == 1 ? 3 : 0));
}

static bool parseNet(char *fields, Bw16SerialNet &net) {
    // Preserve the final empty field emitted for hidden SSIDs.
    char *f[6] = {fields};
    for (int i = 1; i < 6; ++i) {
        char *space = strchr(f[i-1], ' ');
        if (!space || space == f[i-1]) return false;
        *space = 0;
        f[i] = space + 1;
    }
    if (strlen(f[0]) != 17 || strlen(f[3]) >= sizeof(net.security) || !validSsid(f[5])) return false;
    for (int i = 0; i < 17; ++i) {
        if (i % 3 == 2 ? f[0][i] != ':' : !isxdigit((unsigned char)f[0][i])) return false;
    }
    if (!number(f[1], net.channel) || !number(f[2], net.rssi) || net.rssi < -127 || net.rssi > 0)
        return false;
    const int c = net.channel;
    bool five = (c >= 36 && c <= 64 && c % 4 == 0) ||
                (c >= 100 && c <= 144 && c % 4 == 0) ||
                (c >= 149 && c <= 177 && c % 4 == 1);
    if ((!five && (c < 1 || c > 14)) || strcmp(f[4], five ? "5" : "24")) return false;
    strcpy(net.bssid, f[0]);
    strcpy(net.security, f[3]);
    strcpy(net.band, f[4]);
    strcpy(net.ssid_b64, f[5]);
    return true;
}

static Bw16Event processLine(Bw16SerialParser *p, Bw16SerialNet *out, size_t capacity) {
    char *s = p->line;
    if (!strncmp(s, "PONG ", 5)) {
        ++p->saw_ping;
        return Bw16Event::Pong;
    }
    if (!strncmp(s, "INFO ", 5)) {
        ++p->saw_info;
        return Bw16Event::Info;
    }
    if (!strncmp(s, "SCAN_BEGIN ", 11)) {
        if (strcmp(s+11, "DUAL") && strcmp(s+11, "24") && strcmp(s+11, "5"))
            return Bw16Event::Error;
        ++p->saw_scan_begin;
        p->band = !strcmp(s+11, "5") ? 5 : !strcmp(s+11, "24") ? 24 : 0;
        return Bw16Event::Begin;
    }
    if (!strncmp(s, "END_SCAN ", 9)) {
        if (!number(s+9, p->end_count) || p->end_count < 0) return Bw16Event::Error;
        ++p->saw_end_scan;
        return Bw16Event::End;
    }
    if (!strncmp(s, "ERROR ", 6)) return Bw16Event::Error;
    if (strncmp(s, "NET ", 4)) return Bw16Event::None;
    Bw16SerialNet net{};
    if (!parseNet(s+4, net)) {
        ++p->malformed;
        return Bw16Event::Error;
    }
    if ((size_t)p->networks < capacity && out) out[p->networks++] = net;
    else ++p->dropped;
    return Bw16Event::Net;
}

void bw16SerialParserFeed(Bw16SerialParser *p, const uint8_t *data, size_t length,
                          Bw16SerialNet *out, size_t capacity) {
    for (size_t i = 0; i < length; ++i) {
        char c = (char)data[i];
        p->event = Bw16Event::None;
        if (p->discarding) {
            if (c == '\n') p->discarding = false;
        } else if (c == '\n') {
            if (p->length && p->line[p->length-1] == '\r') --p->length;
            p->line[p->length] = 0;
            p->event = processLine(p, out, capacity);
            p->length = 0;
        } else if (c && p->length + 1 < sizeof(p->line) &&
                   (!p->length || p->line[p->length-1] != '\r')) {
            p->line[p->length++] = c;
        } else {
            p->length = 0;
            p->discarding = true;
            ++p->malformed;
            p->event = Bw16Event::Error;
        }
    }
}
