#include "bw16_scanner_menu.h"

#include "bw16_scanner.h"
#include "core/display.h"
#include "core/mykeyboard.h"
#include "core/utils.h"
#include "core/wifi/wifi_common.h"
#include <algorithm>
#include <WiFi.h>
#include <globals.h>

enum class ScanMode { Combined, Native24, Bw16_5, Bw16_24, Bw16_Dual };

struct GuiNetwork {
    String ssid;
    String bssid;
    int rssi;
    int channel;
    String security;
    String band;
    String source;
};

static String espSecurityName(wifi_auth_mode_t auth) {
    switch (auth) {
        case WIFI_AUTH_OPEN: return "Open";
        case WIFI_AUTH_WEP: return "WEP";
        case WIFI_AUTH_WPA_PSK: return "WPA-PSK";
        case WIFI_AUTH_WPA2_PSK: return "WPA2-PSK";
        case WIFI_AUTH_WPA_WPA2_PSK: return "WPA/WPA2-PSK";
        case WIFI_AUTH_WPA2_ENTERPRISE: return "WPA2-Enterprise";
        case WIFI_AUTH_WPA3_PSK: return "WPA3-SAE";
        case WIFI_AUTH_WPA2_WPA3_PSK: return "WPA2/WPA3";
        default: return "Unknown";
    }
}

static bool parseRecord(const String &text, GuiNetwork &network) {
    int fields[5];
    int start = 0;
    for (int i = 0; i < 5; i++) {
        fields[i] = text.indexOf(' ', start);
        if (fields[i] < 0) return false;
        start = fields[i] + 1;
    }
    network.bssid = text.substring(0, fields[0]);
    network.channel = text.substring(fields[0] + 1, fields[1]).toInt();
    network.rssi = text.substring(fields[1] + 1, fields[2]).toInt();
    network.security = text.substring(fields[2] + 1, fields[3]);
    network.band = text.substring(fields[3] + 1, fields[4]);
    String encoded = text.substring(fields[4] + 1);
    network.ssid = "";
    // Base64 decode for SSIDs.
    static const char alphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    uint32_t buffer = 0;
    int bits = 0;
    for (uint32_t i = 0; i < (uint32_t)encoded.length(); i++) {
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
            network.ssid += (char)((buffer >> bits) & 0xff);
            buffer &= (bits ? (1u << bits) - 1 : 0);
        }
    }
    return true;
}

static bool collectNative(std::vector<GuiNetwork> &networks) {
    WiFi.mode(WIFI_STA);
    displayTextLine("Scanning: Native ESP32 2.4 GHz");
    int16_t start = WiFi.scanNetworks(true);
    if (start < 0 && start != WIFI_SCAN_RUNNING) return false;
    uint32_t started = millis();
    int16_t count = start;
    while (count == WIFI_SCAN_RUNNING) {
        if (check(EscPress)) {
            WiFi.scanDelete();
            EscPress = false;
            return false;
        }
        count = WiFi.scanComplete();
        if (count >= 0) break;
        if (count == WIFI_SCAN_FAILED || millis() - started > 60000) {
            WiFi.scanDelete();
            return false;
        }
        delay(50);
    }
    if (count < 0) return false;
    for (int i = 0; i < count; i++) {
        GuiNetwork network;
        network.ssid = WiFi.SSID(i);
        uint8_t *bssid = WiFi.BSSID(i);
        if (bssid) {
            char text[18];
            snprintf(text, sizeof(text), "%02X:%02X:%02X:%02X:%02X:%02X",
                     bssid[0], bssid[1], bssid[2], bssid[3], bssid[4], bssid[5]);
            network.bssid = text;
        }
        network.rssi = WiFi.RSSI(i);
        network.channel = WiFi.channel(i);
        network.security = espSecurityName(WiFi.encryptionType(i));
        network.band = "24";
        network.source = "ESP32";
        networks.push_back(network);
    }
    WiFi.scanDelete();
    return true;
}

static bool collectBw16(uint8_t command, std::vector<GuiNetwork> &networks) {
    displayTextLine(command == 0x12 ? "Scanning: BW16 dual-band" :
                    command == 0x11 ? "Scanning: BW16 5 GHz" : "Scanning: BW16 2.4 GHz");
    if (!BW16Scanner::detect()) return false;
    if (!BW16Scanner::startScan(command)) return false;
    uint32_t started = millis();
    BW16Scanner::ScanStatus status;
    while (millis() - started < 20000) {
        if (check(EscPress)) { returnToMenu = true; return false; }
        if (!BW16Scanner::status(status)) return false;
        if (status.state == 0) break;
        if (status.state == 3) return false;
        delay(100);
    }
    if (status.state != 0) return false;
    for (uint16_t i = 0; i < status.count; i++) {
        BW16Scanner::NetworkRecord record;
        if (!BW16Scanner::record(i, status.generation, record)) break;
        GuiNetwork network;
        if (parseRecord(record.text, network)) {
            network.source = "BW16";
            networks.push_back(network);
        }
    }
    return true;
}

static void runScan(int selected, std::vector<GuiNetwork> &networks) {
    networks.clear();
    bool bw16Ok = true;
    if (selected == 0) {
        displayTextLine("Scanning: Combined ESP32 2.4 GHz");
        collectNative(networks);
        bw16Ok = collectBw16(0x11, networks);
    } else if (selected == 1) {
        collectNative(networks);
    } else if (selected == 2) {
        bw16Ok = collectBw16(0x11, networks);
    } else if (selected == 3) {
        bw16Ok = collectBw16(0x10, networks);
    } else {
        bw16Ok = collectBw16(0x12, networks);
    }
    if (!bw16Ok && selected != 1) displayError("BW16 5 GHz unavailable; native results retained", true);
}

static void showNetworkDetails(const GuiNetwork &network) {
    Serial.println("[BW16_SCANNER] state=details");
    EscPress = false;
    SelPress = false;
    drawStatusBar();
    drawMainBorder();
    const int detailsTextSize = FP;
    tft.setTextSize(detailsTextSize);
    tft.setTextColor(bruceConfig.priColor, bruceConfig.bgColor);

    int y = STATUS_BAR_HEIGHT + 4;
    String ssid = network.ssid.length() ? network.ssid : "<hidden>";
    int ssidMaxChars = (tftWidth - 2 * BORDER_PAD_X) / (LW * detailsTextSize);
    if ((int)ssid.length() > ssidMaxChars) ssid = ssid.substring(0, ssidMaxChars);
    tft.drawCentreString(ssid, tftWidth / 2, y, 1);
    y += LH * detailsTextSize + 3;
    tft.drawString("BSSID: " + network.bssid, BORDER_PAD_X, y);
    y += LH * detailsTextSize + 2;
    String bandText = network.band == "24" ? String("Band: 2.4 GHz") : String("Band: 5 GHz");
    tft.drawString(bandText + "  CH: " + String(network.channel), BORDER_PAD_X, y);
    y += LH * detailsTextSize + 2;
    tft.drawString("RSSI: " + String(network.rssi) + " dBm", BORDER_PAD_X, y);
    y += LH * detailsTextSize + 2;
    tft.drawString("Auth: " + network.security, BORDER_PAD_X, y);
    y += LH * detailsTextSize + 2;
    tft.drawString("Radio: " + network.source + " (" +
                       (network.source == "BW16" ? "I2C" : "native") + ")", BORDER_PAD_X, y);
    y += LH * detailsTextSize + 5;
    tft.drawString("Back", BORDER_PAD_X, y);

    while (true) {
        if (check(EscPress) || check(SelPress) || returnToMenu) {
            EscPress = false;
            SelPress = false;
            Serial.println("[BW16_SCANNER] state=results (details dismissed)");
            return;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
}

void bw16WifiScannerMenu() {
    returnToMenu = false;
    std::vector<Option> modeOptions = {
        {"Combined ESP32 2.4 + BW16 5", []() {}},
        {"Native ESP32 2.4", []() {}},
        {"BW16 5 GHz", []() {}},
        {"BW16 2.4 GHz", []() {}},
        {"BW16 dual-band", []() {}},
    };
    options = modeOptions;
    addOptionToMainMenu();
    int selected = loopOptions(options, MENU_TYPE_SUBMENU, "Wi-Fi scan mode");
    if (selected < 0 || selected >= 5 || returnToMenu) return;
    std::vector<GuiNetwork> networks;
    bool scanRequested = true;
    int resultsIndex = 0;
    Serial.println("[BW16_SCANNER] state=mode");
    while (!returnToMenu) {
        if (scanRequested) {
            Serial.println("[BW16_SCANNER] state=scanning");
            Serial.printf("[BW16_SCANNER] scan start mode=%d\n", selected);
            runScan(selected, networks);
            std::sort(networks.begin(), networks.end(),
                      [](const GuiNetwork &a, const GuiNetwork &b) { return a.rssi > b.rssi; });
            Serial.printf("[BW16_SCANNER] scan complete count=%u\n", (unsigned)networks.size());
            scanRequested = false;
            resultsIndex = 0;
            Serial.println("[BW16_SCANNER] state=results");
        }

        options.clear();
        options.push_back({"Rescan", []() {}});
        for (const auto &network : networks) {
            String label = (network.ssid.length() ? network.ssid : "<hidden>");
            String bandLabel = network.band == "24" ? "2.4" : "5";
            label += " [" + bandLabel + " " + network.source + "] " +
                     String(network.rssi) + " dBm";
            options.push_back({label, []() {}});
        }
        if (networks.empty()) options.push_back({"No networks found", []() {}});
        addOptionToMainMenu();
        int resultIndex = loopOptions(options, MENU_TYPE_SUBMENU, "Scan results", resultsIndex);
        if (returnToMenu) break;
        if (resultIndex < 0) {
            Serial.println("[BW16_SCANNER] state=mode");
            options = modeOptions;
            addOptionToMainMenu();
            int modeIndex = loopOptions(options, MENU_TYPE_SUBMENU, "Wi-Fi scan mode");
            if (modeIndex < 0 || modeIndex >= 5 || returnToMenu) break;
            selected = modeIndex;
            scanRequested = true;
            continue;
        }
        resultsIndex = resultIndex;
        if (resultIndex == 0) {
            scanRequested = true;
            continue;
        }
        int networkIndex = resultIndex - 1;
        if (networkIndex >= 0 && networkIndex < (int)networks.size()) {
            showNetworkDetails(networks[networkIndex]);
            EscPress = false;
            SelPress = false;
        }
    }
}
