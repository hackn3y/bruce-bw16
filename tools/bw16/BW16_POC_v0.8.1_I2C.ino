#include <WiFi.h>
#include <wifi_conf.h>
#include <Wire.h>

#define BW16_POC_FW_VERSION "0.8.1"
#define BW16_POC_UART_BAUD 115200
#define BW16_POC_SCAN_TIMEOUT_MS 15000
#define BW16_POC_I2C_ADDRESS 0x2A
#define BW16_I2C_PING 0x01
#define BW16_I2C_INFO 0x02
#define BW16_I2C_STATUS 0x03
#define BW16_I2C_SCAN_24 0x10
#define BW16_I2C_SCAN_5 0x11
#define BW16_I2C_SCAN_DUAL 0x12
#define BW16_I2C_SCAN_STATUS 0x20
#define BW16_I2C_COUNT 0x21
#define BW16_I2C_RECORD 0x22
#define BW16_I2C_CHUNK 0x30
#define BW16_I2C_FRAME_SIZE 64
#define BW16_I2C_PROTOCOL_VERSION 8
#define BW16_I2C_STATUS_OK 0
#define BW16_I2C_STATUS_BUSY 1
#define BW16_I2C_STATUS_ERROR 2

static uint8_t networkCount;
static char ssids[WL_NETWORKS_LIST_MAXNUM][WL_SSID_MAX_LENGTH];
static int32_t rssi[WL_NETWORKS_LIST_MAXNUM];
static uint32_t security[WL_NETWORKS_LIST_MAXNUM];
static uint8_t channels[WL_NETWORKS_LIST_MAXNUM];
static char bssids[WL_NETWORKS_LIST_MAXNUM][18];
static volatile bool scanComplete;
static volatile uint32_t scanCallbackInvocations;
static volatile uint8_t i2cCommand;
static volatile uint8_t i2cArgument1;
static volatile uint8_t i2cArgument2;
static volatile uint8_t i2cTransactionHi;
static volatile uint8_t i2cTransactionLo;
static volatile uint16_t i2cChunkOffset;
static volatile bool i2cCommandPending;
static volatile bool i2cResponseReady;
static uint8_t i2cResponseFrame[BW16_I2C_FRAME_SIZE];
static volatile bool i2cScanRunning;
static uint8_t i2cScanBand;
static char i2cChunkBuffer[2048];
static volatile uint16_t i2cScanGeneration;
static volatile bool i2cScanWorkerActive;
static volatile uint8_t i2cScanStartBand;
static volatile bool i2cScanFailed;
static uint16_t i2cLastScanTransaction;
static uint8_t i2cLastScanCommand;
static bool i2cHasLastScanTransaction;

static String securityName(uint32_t type);
static String base64Encode(const char *input);
static bool isSelectedBand(uint8_t channel, uint8_t band);
static void buildI2cChunkBuffer(uint8_t band);
static rtw_result_t scanResultHandler(rtw_scan_handler_result_t *mallocedScanResult);

static void i2cScanWorker(void *) {
    i2cScanWorkerActive = true;
    i2cScanRunning = true;
    i2cScanFailed = false;
    networkCount = 0;
    scanComplete = false;
    uint32_t startedAt = millis();
    if (wifi_scan_networks(scanResultHandler, NULL) != RTW_SUCCESS) {
        i2cScanRunning = false;
        i2cScanFailed = true;
        i2cScanWorkerActive = false;
        vTaskDelete(NULL);
        return;
    }
    while (!scanComplete && millis() - startedAt < BW16_POC_SCAN_TIMEOUT_MS) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (!scanComplete) i2cScanFailed = true;
    i2cScanRunning = false;
    if (scanComplete) buildI2cChunkBuffer(i2cScanBand);
    i2cScanWorkerActive = false;
    vTaskDelete(NULL);
}

static void i2cReceiveHandler(int length) {
    if (length <= 0 || length > 16) return;
    i2cCommand = (uint8_t)Wire.read();
    i2cTransactionHi = Wire.available() ? (uint8_t)Wire.read() : 0;
    i2cTransactionLo = Wire.available() ? (uint8_t)Wire.read() : 0;
    i2cArgument1 = Wire.available() ? (uint8_t)Wire.read() : 0;
    i2cArgument2 = Wire.available() ? (uint8_t)Wire.read() : 0;
    while (Wire.available()) Wire.read();
    i2cCommandPending = true;
    i2cResponseReady = false;
}

static void i2cRequestHandler() {
    if (!i2cResponseReady) {
        memset(i2cResponseFrame, 0, sizeof(i2cResponseFrame));
        i2cResponseFrame[0] = 0xA5;
        i2cResponseFrame[1] = 0x5A;
        i2cResponseFrame[2] = 0xFF;
    }
    Wire.write(i2cResponseFrame, BW16_I2C_FRAME_SIZE);
}

static void setI2cFrame(uint8_t kind, const uint8_t *payload, uint8_t length) {
    if (length > 54) length = 54;
    memset(i2cResponseFrame, 0, sizeof(i2cResponseFrame));
    i2cResponseFrame[0] = 0xA5;
    i2cResponseFrame[1] = 0x5A;
    i2cResponseFrame[2] = kind;
    i2cResponseFrame[3] = length + 6;
    i2cResponseFrame[4] = BW16_I2C_PROTOCOL_VERSION;
    i2cResponseFrame[5] = i2cTransactionHi;
    i2cResponseFrame[6] = i2cTransactionLo;
    i2cResponseFrame[7] = BW16_I2C_STATUS_OK;
    i2cResponseFrame[8] = (uint8_t)(i2cScanGeneration >> 8);
    i2cResponseFrame[9] = (uint8_t)i2cScanGeneration;
    if (payload != NULL && length) memcpy(i2cResponseFrame + 10, payload, length);
    i2cResponseReady = true;
}

static uint16_t i2cFilteredCount(uint8_t band) {
    uint16_t count = 0;
    for (int i = 0; i < networkCount; i++) {
        if (isSelectedBand(channels[i], band)) count++;
    }
    return count;
}

static void buildI2cChunkBuffer(uint8_t band) {
    i2cChunkBuffer[0] = 0;
    for (int i = 0; i < networkCount && strlen(i2cChunkBuffer) < sizeof(i2cChunkBuffer) - 180; i++) {
        if (!isSelectedBand(channels[i], band)) continue;
        char line[180];
        snprintf(line, sizeof(line), "%s %u %ld %s %u %s\n",
                 bssids[i], channels[i], (long)rssi[i], securityName(security[i]).c_str(),
                 channels[i] <= 14 ? 24 : 5, base64Encode(ssids[i]).c_str());
        strncat(i2cChunkBuffer, line, sizeof(i2cChunkBuffer) - strlen(i2cChunkBuffer) - 1);
    }
}

static void processI2cCommands() {
    if (!i2cCommandPending) return;

    i2cCommandPending = false;
    switch (i2cCommand) {
        case BW16_I2C_PING:
        {
            char payload[32];
            snprintf(payload, sizeof(payload), "PONG BW16_POC=%s", BW16_POC_FW_VERSION);
            setI2cFrame(BW16_I2C_PING, (uint8_t *)payload, strlen(payload));
            break;
        }
        case BW16_I2C_INFO:
        {
            char payload[32];
            snprintf(payload, sizeof(payload), "INFO BW16_POC=%s", BW16_POC_FW_VERSION);
            setI2cFrame(BW16_I2C_INFO, (uint8_t *)payload, strlen(payload));
            break;
        }
        case BW16_I2C_STATUS:
        {
            const char payload[] = "STATUS READY";
            setI2cFrame(BW16_I2C_STATUS, (const uint8_t *)payload, sizeof(payload) - 1);
            break;
        }
        case BW16_I2C_SCAN_24:
        case BW16_I2C_SCAN_5:
        case BW16_I2C_SCAN_DUAL:
        {
            uint16_t transaction = ((uint16_t)i2cTransactionHi << 8) | i2cTransactionLo;
            if (i2cHasLastScanTransaction && i2cLastScanTransaction == transaction &&
                i2cLastScanCommand == i2cCommand) {
                uint8_t payload[] = {(uint8_t)(i2cScanRunning ? 0x01 : (scanComplete ? 0x00 : 0x02)), 0, 0};
                setI2cFrame(BW16_I2C_SCAN_STATUS, payload, sizeof(payload));
                break;
            }
            if (i2cScanRunning || i2cScanWorkerActive) {
                uint8_t payload[] = {BW16_I2C_STATUS_BUSY, 0, 0};
                setI2cFrame(BW16_I2C_SCAN_STATUS, payload, sizeof(payload));
                break;
            }
            i2cScanBand = i2cCommand == BW16_I2C_SCAN_24 ? 24 :
                          i2cCommand == BW16_I2C_SCAN_5 ? 5 : 0;
            i2cLastScanTransaction = transaction;
            i2cLastScanCommand = i2cCommand;
            i2cHasLastScanTransaction = true;
            i2cScanGeneration++;
            i2cScanRunning = true;
            i2cScanWorkerActive = true;
            uint8_t payload[] = {0x01, 0, 0};
            setI2cFrame(BW16_I2C_SCAN_STATUS, payload, sizeof(payload));
            if (xTaskCreate(i2cScanWorker, "BW16Scan", 4096, NULL, 2, NULL) != pdPASS) {
                i2cScanRunning = false;
                i2cScanWorkerActive = false;
                i2cScanFailed = true;
            }
            break;
        }
        case BW16_I2C_SCAN_STATUS:
        {
            uint16_t count = i2cFilteredCount(i2cScanBand);
            uint8_t payload[] = {(uint8_t)(i2cScanRunning ? 0x01 : (i2cScanFailed ? 0x03 : (scanComplete ? 0x00 : 0x02))),
                                 (uint8_t)(count >> 8), (uint8_t)count,
                                 (uint8_t)(i2cScanGeneration >> 8), (uint8_t)i2cScanGeneration};
            setI2cFrame(BW16_I2C_SCAN_STATUS, payload, sizeof(payload));
            break;
        }
        case BW16_I2C_COUNT:
        {
            uint16_t count = i2cFilteredCount(i2cScanBand);
            uint8_t payload[] = {(uint8_t)(count >> 8), (uint8_t)count,
                                 (uint8_t)(i2cScanGeneration >> 8), (uint8_t)i2cScanGeneration};
            setI2cFrame(BW16_I2C_COUNT, payload, sizeof(payload));
            break;
        }
        case BW16_I2C_RECORD:
        {
            uint16_t wanted = ((uint16_t)i2cArgument1 << 8) | i2cArgument2;
            uint16_t emitted = 0;
            uint8_t record[46] = {0};
            for (int i = 0; i < networkCount; i++) {
                if (!isSelectedBand(channels[i], i2cScanBand)) continue;
                if (emitted++ != wanted) continue;
                // Compact record: BSSID[6], channel, RSSI, security, band, SSID length, SSID bytes.
                for (int octet = 0; octet < 6; octet++) {
                    record[octet] = (uint8_t)strtoul(bssids[i] + octet * 3, NULL, 16);
                }
                record[6] = channels[i];
                record[7] = (uint8_t)(int16_t)rssi[i];
                uint32_t securityValue = security[i];
                record[8] = (uint8_t)(securityValue >> 24);
                record[9] = (uint8_t)(securityValue >> 16);
                record[10] = (uint8_t)(securityValue >> 8);
                record[11] = (uint8_t)securityValue;
                record[12] = channels[i] <= 14 ? 24 : 5;
                uint8_t ssidLength = strlen(ssids[i]);
                if (ssidLength > 32) ssidLength = 32;
                record[13] = ssidLength;
                memcpy(record + 14, ssids[i], ssidLength);
                break;
            }
            setI2cFrame(BW16_I2C_RECORD, record, emitted > wanted ? 14 + record[13] : 0);
            break;
        }
        case BW16_I2C_CHUNK:
        {
            i2cChunkOffset = ((uint16_t)i2cArgument1 << 8) | i2cArgument2;
            uint16_t total = strlen(i2cChunkBuffer);
            uint16_t remaining = i2cChunkOffset < total ? total - i2cChunkOffset : 0;
            uint8_t chunk[51];
            uint8_t length = remaining > sizeof(chunk) ? sizeof(chunk) : remaining;
            memcpy(chunk, i2cChunkBuffer + i2cChunkOffset, length);
            uint8_t framePayload[54];
            framePayload[0] = (uint8_t)(i2cChunkOffset >> 8);
            framePayload[1] = (uint8_t)i2cChunkOffset;
            framePayload[2] = length;
            memcpy(framePayload + 3, chunk, length);
            setI2cFrame(BW16_I2C_CHUNK, framePayload, length + 3);
            break;
        }
        default:
        {
            const char payload[] = "ERROR unknown_i2c_command";
            setI2cFrame(0xFE, (const uint8_t *)payload, sizeof(payload) - 1);
            break;
        }
    }
}

static rtw_result_t scanResultHandler(rtw_scan_handler_result_t *mallocedScanResult) {
    rtw_scan_result_t *record;
    scanCallbackInvocations++;
    if (mallocedScanResult->scan_complete == RTW_TRUE) {
        scanComplete = true;
        return RTW_SUCCESS;
    }

    record = &mallocedScanResult->ap_details;
    record->SSID.val[record->SSID.len] = 0;
    if (networkCount < WL_NETWORKS_LIST_MAXNUM) {
        strncpy(ssids[networkCount], (char *)record->SSID.val, WL_SSID_MAX_LENGTH - 1);
        ssids[networkCount][WL_SSID_MAX_LENGTH - 1] = 0;
        rssi[networkCount] = record->signal_strength;
        security[networkCount] = record->security;
        channels[networkCount] = record->channel;
        sprintf(
            bssids[networkCount],
            "%02X:%02X:%02X:%02X:%02X:%02X",
            record->BSSID.octet[0],
            record->BSSID.octet[1],
            record->BSSID.octet[2],
            record->BSSID.octet[3],
            record->BSSID.octet[4],
            record->BSSID.octet[5]
        );
        networkCount++;
    }
    return RTW_SUCCESS;
}

static String securityName(uint32_t type) {
    switch (type) {
        case RTW_SECURITY_OPEN: return "OPEN";
        case RTW_SECURITY_WEP_PSK: return "WEP";
        case RTW_SECURITY_WPA_TKIP_PSK: return "WPA_TKIP";
        case RTW_SECURITY_WPA_AES_PSK: return "WPA_AES";
        case RTW_SECURITY_WPA2_AES_PSK: return "WPA2_AES";
        case RTW_SECURITY_WPA2_TKIP_PSK: return "WPA2_TKIP";
        case RTW_SECURITY_WPA2_MIXED_PSK: return "WPA2_MIXED";
        case RTW_SECURITY_WPA_WPA2_MIXED_PSK: return "WPA_WPA2_MIXED";
        case RTW_SECURITY_WPA3_AES_PSK: return "WPA3_AES";
        case RTW_SECURITY_WPA2_WPA3_MIXED: return "WPA2_WPA3";
        default: return "UNKNOWN";
    }
}

static String base64Encode(const char *input) {
    static const char alphabet[] =
        "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    String output;
    uint32_t length = strlen(input);
    for (uint32_t i = 0; i < length; i += 3) {
        uint32_t chunk = ((uint8_t)input[i] << 16);
        if (i + 1 < length) chunk |= ((uint8_t)input[i + 1] << 8);
        if (i + 2 < length) chunk |= (uint8_t)input[i + 2];
        output += alphabet[(chunk >> 18) & 0x3f];
        output += alphabet[(chunk >> 12) & 0x3f];
        output += (i + 1 < length) ? alphabet[(chunk >> 6) & 0x3f] : '=';
        output += (i + 2 < length) ? alphabet[chunk & 0x3f] : '=';
    }
    return output;
}

static bool isSelectedBand(uint8_t channel, uint8_t band) {
    if (band == 24) return channel <= 14;
    if (band == 5) return channel >= 36;
    return channel <= 14 || channel >= 36;
}

static void runScan(uint8_t band, Print &output, bool verbose) {
    uint32_t elapsedMs;
    bool completed;
    networkCount = 0;
    scanComplete = false;
    scanCallbackInvocations = 0;
    uint32_t startedAt = millis();
    int apiResult = wifi_scan_networks(scanResultHandler, NULL);
    if (verbose) {
        Serial.print("SCAN_DIAG api_result=");
        Serial.println(apiResult);
    }

    if (apiResult != RTW_SUCCESS) {
        output.println("ERROR scan_failed");
        return;
    }

    while (!scanComplete && (millis() - startedAt) < BW16_POC_SCAN_TIMEOUT_MS) {
        delay(10);
    }
    elapsedMs = millis() - startedAt;
    completed = scanComplete;

    if (verbose) {
        Serial.print("SCAN_DIAG elapsed_ms=");
        Serial.println(elapsedMs);
        Serial.print("SCAN_DIAG completed=");
        Serial.println(completed ? "true" : "false");
        Serial.print("SCAN_DIAG callback_invocations=");
        Serial.println(scanCallbackInvocations);
        Serial.print("SCAN_DIAG raw_network_count=");
        Serial.println(networkCount);
        Serial.print("SCAN_DIAG channels=");
        for (int i = 0; i < networkCount; i++) {
            if (i > 0) Serial.print(',');
            Serial.print(channels[i]);
        }
        Serial.println();
    }

    if (!completed) {
        output.println("ERROR scan_timeout");
        return;
    }

    output.print("SCAN_BEGIN ");
    output.println(band == 24 ? "24" : band == 5 ? "5" : "DUAL");
    int count = networkCount;
    uint32_t emitted = 0;
    for (int i = 0; i < count; i++) {
        if (!isSelectedBand(channels[i], band)) continue;
        output.print("NET ");
        output.print(bssids[i]);
        output.print(' ');
        output.print(channels[i]);
        output.print(' ');
        output.print(rssi[i]);
        output.print(' ');
        output.print(securityName(security[i]));
        output.print(' ');
        output.print(channels[i] <= 14 ? "24" : "5");
        output.print(' ');
        output.println(base64Encode(ssids[i]));
        emitted++;
    }
    output.print("END_SCAN ");
    output.println(emitted);
    if (verbose) {
        Serial.print("SCAN_DIAG filtered_network_count=");
        Serial.println(emitted);
    }
}

static void printBanner(Print &output) {
    output.println("BW16_POC startup");
    output.print("Firmware: ");
    output.println(BW16_POC_FW_VERSION);
    output.println("Type HELP for commands");
}

static void printHelp(Print &output) {
    output.println("Supported commands:");
    output.println("PING");
    output.println("INFO");
    output.println("SCAN 24");
    output.println("SCAN 5");
    output.println("SCAN DUAL");
    output.println("SCAN RAW");
    output.println("HELP");
}

static void runRawScan(Print &output, bool verbose) {
    uint32_t startedAt = millis();
    int count = WiFi.scanNetworks();
    uint32_t elapsedMs = millis() - startedAt;

    if (verbose) {
        Serial.print("RAW_SCAN_DIAG api_result=");
        Serial.println(count);
        Serial.print("RAW_SCAN_DIAG elapsed_ms=");
        Serial.println(elapsedMs);
    }

    if (count < 0) {
        output.println("ERROR scan_failed");
        return;
    }

    output.println("RAW_BEGIN");
    for (int i = 0; i < count; i++) {
        output.print("RAW ");
        output.print(i);
        output.print(' ');
        output.print(WiFi.RSSI(i));
        output.print(' ');
        output.print(WiFi.encryptionTypeEx(i));
        output.print(' ');
        output.println(base64Encode(WiFi.SSID(i)));
    }
    output.print("END_RAW ");
    output.println(count);
}

static void processCommand(const String &command, Print &output, bool verbose) {
    if (command == "PING") {
        output.print("PONG BW16_POC=");
        output.println(BW16_POC_FW_VERSION);
    } else if (command == "INFO") {
        output.print("INFO BW16_POC=");
        output.println(BW16_POC_FW_VERSION);
    } else if (command == "SCAN 24") {
        runScan(24, output, verbose);
    } else if (command == "SCAN 5") {
        runScan(5, output, verbose);
    } else if (command == "SCAN DUAL") {
        runScan(0, output, verbose);
    } else if (command == "SCAN RAW") {
        runRawScan(output, verbose);
    } else if (command == "HELP") {
        printHelp(output);
    } else if (command.length() != 0) {
        output.println("ERROR unknown_command");
    }
}

static void processInterface(Stream &input, Print &output, bool verbose) {
    if (!input.available()) return;

    String command = input.readStringUntil('\n');
    command.trim();
    processCommand(command, output, verbose);
}

void setup() {
    Serial.begin(BW16_POC_UART_BAUD);
    Serial1.begin(BW16_POC_UART_BAUD);
    Wire.begin(BW16_POC_I2C_ADDRESS);
    Wire.onReceive(i2cReceiveHandler);
    Wire.onRequest(i2cRequestHandler);
    uint8_t stationStatus = WiFi.status();
    Serial.print("STATION_INIT status=");
    Serial.println(stationStatus);
    Serial.print("I2C_PERIPHERAL address=0x");
    Serial.println(BW16_POC_I2C_ADDRESS, HEX);
    Serial.println("I2C_PING 0x01; I2C_INFO 0x02; I2C_STATUS 0x03");
    printBanner(Serial);
    printBanner(Serial1);
}

void loop() {
    processI2cCommands();
    processInterface(Serial, Serial, true);
    processInterface(Serial1, Serial1, false);
    delay(2);
}
