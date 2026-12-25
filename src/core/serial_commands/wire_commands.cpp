#if !defined(LITE_VERSION)
#include "wire_commands.h"
#include "modules/wifi/bw16_poc.h"
#include "modules/wifi/bw16_scanner.h"
#include "modules/wire/wire_tools.h"
#include <globals.h>

static constexpr uint8_t BW16_I2C_ADDRESS = 0x2A;
static constexpr uint8_t BW16_I2C_PING = 0x01;
static constexpr uint8_t BW16_I2C_INFO = 0x02;
static constexpr uint8_t BW16_I2C_STATUS = 0x03;
static constexpr uint8_t BW16_I2C_SCAN_24 = 0x10;
static constexpr uint8_t BW16_I2C_SCAN_5 = 0x11;
static constexpr uint8_t BW16_I2C_SCAN_DUAL = 0x12;
static constexpr uint8_t BW16_I2C_SCAN_STATUS = 0x20;
static constexpr uint8_t BW16_I2C_COUNT = 0x21;
static constexpr uint8_t BW16_I2C_RECORD = 0x22;
static constexpr uint8_t BW16_I2C_CHUNK = 0x30;
static constexpr uint8_t BW16_I2C_PROTOCOL_VERSION = 8;
static uint16_t bw16I2cNextTransaction = 1;

static bool bw16I2cWriteRead(uint8_t command, const uint8_t *arguments, uint8_t argumentCount,
                             uint8_t expectedKind, uint8_t &frameKind, uint8_t *payload,
                             uint8_t &payloadLength) {
    I2CLease lease = i2cLeaseBus(I2CBusId::Sys);
    if (!lease) {
        serialDevice->println("ERROR: BW16 I2C bus unavailable");
        return false;
    }
    lease.setTimeOut(50);

    TwoWire *wire = lease.wire();
    if (wire == nullptr) return false;

    uint16_t transaction = bw16I2cNextTransaction++;
    if (bw16I2cNextTransaction == 0) bw16I2cNextTransaction = 1;
    wire->beginTransmission(BW16_I2C_ADDRESS);
    wire->write(command);
    wire->write((uint8_t)(transaction >> 8));
    wire->write((uint8_t)transaction);
    for (uint8_t i = 0; i < argumentCount; i++) wire->write(arguments[i]);
    if (wire->endTransmission() != 0) {
        serialDevice->println("ERROR: BW16 I2C command write failed");
        return false;
    }

    for (uint8_t attempt = 0; attempt < 10; attempt++) {
        delay(attempt == 0 ? 5 : 2);
        uint8_t buffer[64];
        size_t received = wire->requestFrom((int)BW16_I2C_ADDRESS, (int)sizeof(buffer));
        size_t count = 0;
        while (wire->available() && count < sizeof(buffer)) {
            buffer[count++] = (uint8_t)wire->read();
        }
        if (received == 0 && count == 0) continue;
        if (count < 10 || buffer[0] != 0xA5 || buffer[1] != 0x5A) continue;
        frameKind = buffer[2];
        if (frameKind != expectedKind || buffer[4] != BW16_I2C_PROTOCOL_VERSION) continue;
        if (buffer[5] != (uint8_t)(transaction >> 8) || buffer[6] != (uint8_t)transaction) continue;
        if (buffer[3] < 6 || buffer[3] > 60) continue;
        payloadLength = buffer[3] - 6;
        if (payloadLength > 54) payloadLength = 54;
        if (payload != nullptr) memcpy(payload, buffer + 10, payloadLength);
        return frameKind != 0xFF;
    }
    serialDevice->println("ERROR: BW16 I2C response timeout");
    return false;
}

static bool bw16I2cTransaction(uint8_t command, String &response) {
    uint8_t kind = 0;
    uint8_t buffer[60] = {0};
    uint8_t length = 0;
    if (!bw16I2cWriteRead(command, nullptr, 0, command, kind, buffer, length)) return false;
    response = "";
    for (uint8_t i = 0; i < length; i++) response += (char)buffer[i];
    return true;
}

uint32_t wireBw16I2cDetectCallback(cmd *c) {
    serialDevice->println(BW16Scanner::detect()
                             ? "OK: BW16 I2C device detected at 0x2A"
                             : "ERROR: BW16 I2C device not detected at 0x2A");
    return BW16Scanner::detect();
}

uint32_t wireBw16I2cPingCallback(cmd *c) {
    String response;
    if (!BW16Scanner::ping(response)) {
        serialDevice->println("ERROR: BW16 I2C response timeout");
        return false;
    }
    serialDevice->println(response);
    return true;
}

uint32_t wireBw16I2cInfoCallback(cmd *c) {
    String response;
    if (!BW16Scanner::info(response)) {
        serialDevice->println("ERROR: BW16 I2C response timeout");
        return false;
    }
    serialDevice->println(response);
    return true;
}

static uint32_t wireBw16I2cStartScan(uint8_t command) {
    if (!BW16Scanner::startScan(command)) {
        serialDevice->println("ERROR: BW16 I2C response timeout");
        return false;
    }
    serialDevice->println("I2C_SCAN_START ACK");
    return true;
}

uint32_t wireBw16I2cScan24Callback(cmd *c) { return wireBw16I2cStartScan(BW16_I2C_SCAN_24); }
uint32_t wireBw16I2cScan5Callback(cmd *c) { return wireBw16I2cStartScan(BW16_I2C_SCAN_5); }
uint32_t wireBw16I2cScanDualCallback(cmd *c) { return wireBw16I2cStartScan(BW16_I2C_SCAN_DUAL); }

uint32_t wireBw16I2cScanStatusCallback(cmd *c) {
    BW16Scanner::ScanStatus status;
    if (!BW16Scanner::status(status)) {
        serialDevice->println("ERROR: BW16 I2C response timeout");
        return false;
    }
    serialDevice->println("I2C_SCAN_STATUS state=" + String((unsigned int)status.state) +
                          " count=" + String((unsigned int)status.count) +
                          " generation=" + String((unsigned int)status.generation));
    return true;
}

uint32_t wireBw16I2cCountCallback(cmd *c) {
    uint16_t count = 0, generation = 0;
    if (!BW16Scanner::count(count, generation)) {
        serialDevice->println("ERROR: BW16 I2C response timeout");
        return false;
    }
    serialDevice->println("I2C_SCAN_COUNT " + String((unsigned int)count) +
                          " generation=" + String((unsigned int)generation));
    return true;
}

uint32_t wireBw16I2cRecordCallback(cmd *c) {
    Command command(c);
    uint16_t index = (uint16_t)strtoul(command.getArgument("index").getValue().c_str(), nullptr, 10);
    BW16Scanner::ScanStatus status;
    if (!BW16Scanner::status(status)) return false;
    BW16Scanner::NetworkRecord record;
    if (!BW16Scanner::record(index, status.generation, record)) {
        serialDevice->println("ERROR: BW16 I2C record index " + String((unsigned int)index) +
                              " out of range");
        return false;
    }
    serialDevice->println(record.text);
    return true;
}

uint32_t wireBw16I2cRecordRawCallback(cmd *c) {
    Command command(c);
    uint16_t index = (uint16_t)strtoul(command.getArgument("index").getValue().c_str(), nullptr, 10);
    BW16Scanner::ScanStatus status;
    if (!BW16Scanner::status(status)) return false;
    uint8_t payload[54] = {};
    uint8_t length = 0;
    uint16_t generation = 0;
    if (!BW16Scanner::recordRaw(index, status.generation, payload, length, generation)) {
        serialDevice->println("ERROR: BW16 I2C recordraw failed");
        return false;
    }
    serialDevice->print("I2C_RECORDRAW generation=" + String((unsigned int)generation) +
                        " length=" + String((unsigned int)length) + " data=");
    for (uint8_t i = 0; i < length; i++) {
        if (payload[i] < 16) serialDevice->print("0");
        serialDevice->print(String(payload[i], HEX));
        if (i + 1 < length) serialDevice->print(" ");
    }
    serialDevice->println();
    return true;
}

uint32_t wireBw16I2cChunkCallback(cmd *c) {
    Command command(c);
    uint16_t offset = (uint16_t)strtoul(command.getArgument("offset").getValue().c_str(), nullptr, 10);
    BW16Scanner::ScanStatus status;
    if (!BW16Scanner::status(status)) return false;
    uint8_t data[54] = {}, length = 0;
    uint16_t generation = 0;
    if (!BW16Scanner::chunk(offset, status.generation, data, length, generation) || length == 0) {
        serialDevice->println("ERROR: BW16 I2C chunk offset " + String((unsigned int)offset) +
                              " out of range");
        return false;
    }
    serialDevice->print("I2C_CHUNK offset=" + String((unsigned int)offset) +
                        " length=" + String((unsigned int)length) + " data=");
    serialDevice->write(data, length);
    serialDevice->println();
    return true;
}

/*********************************************************************
**  wire uart ...
**********************************************************************/
uint32_t wireUartBeginCallback(cmd *c) {
    Command command(c);

    Argument baudArg = command.getArgument("baud");
    Argument rxArg = command.getArgument("rx");
    Argument txArg = command.getArgument("tx");
    uint32_t baud = (uint32_t)strtoul(baudArg.getValue().c_str(), nullptr, 10);
    int rx = (int)strtol(rxArg.getValue().c_str(), nullptr, 10);
    int tx = (int)strtol(txArg.getValue().c_str(), nullptr, 10);

    if (baud < 300 || baud > 5000000) {
        serialDevice->println("ERROR: baud must be 300..5000000");
        return false;
    }
    if (!wire_uart_begin(baud, (int8_t)rx, (int8_t)tx)) {
        serialDevice->println("ERROR: open failed (check rx/tx pins and USB-serial bridge)");
        return false;
    }
    serialDevice->println(wire_uart_status());
    return true;
}

uint32_t wireUartSendCallback(cmd *c) {
    Command command(c);
    Argument textArg = command.getArgument("text");
    String text = textArg.getValue();
    if (text.isEmpty()) {
        serialDevice->println("ERROR: empty text");
        return false;
    }
    int sent = wire_uart_send(text + "\n");
    if (sent < 0) {
        serialDevice->println("ERROR: not open (wire uart begin)");
        return false;
    }
    serialDevice->println("SENT " + String(sent) + " bytes");
    return true;
}

uint32_t wireUartReadCallback(cmd *c) {
    Command command(c);
    Argument timeoutArg = command.getArgument("timeout");
    uint32_t timeoutMs = (uint32_t)strtoul(timeoutArg.getValue().c_str(), nullptr, 10);
    if (timeoutMs == 0 || timeoutMs > 60000) timeoutMs = 1000;

    String out;
    int received = wire_uart_read(out, timeoutMs);
    if (received < 0) {
        serialDevice->println("ERROR: not open (wire uart begin)");
        return false;
    }
    serialDevice->println("RECV " + String(received) + " bytes");
    if (received) serialDevice->println(out);
    return true;
}

uint32_t wireUartEndCallback(cmd *c) {
    wire_uart_end();
    serialDevice->println("UART closed");
    return true;
}

uint32_t wireUartStatusCallback(cmd *c) {
    serialDevice->println(wire_uart_status());
    return true;
}

/*********************************************************************
**  wire i2c ...
**********************************************************************/
uint32_t wireI2cScanCallback(cmd *c) {
    Command command(c);
    int sda = (int)strtol(command.getArgument("sda").getValue().c_str(), nullptr, 10);
    int scl = (int)strtol(command.getArgument("scl").getValue().c_str(), nullptr, 10);

    std::vector<WireI2cDevice> found;
    int count = wire_i2c_scan(found, (int8_t)sda, (int8_t)scl);
    if (count < 0) {
        serialDevice->println("ERROR: set sda/scl pins or configure i2c_bus first");
        return false;
    }
    serialDevice->println("FOUND " + String(count) + " device(s):");
    for (const WireI2cDevice &dev : found) {
        serialDevice->println("0x" + String(dev.addr, HEX) + " " + i2cBusLabel(dev.bus));
    }
    return true;
}

// Target bus: explicit sda/scl pins win; otherwise i2c_bus, or sys_i2c only with -sys (system
// peripherals live there, so it is never picked implicitly).
static bool wireI2cParseAddrReg(
    Command &command, uint8_t &addr, uint8_t &reg, I2CBusId &bus, int8_t &sda, int8_t &scl
) {
    addr = (uint8_t)strtoul(command.getArgument("addr").getValue().c_str(), nullptr, 16);
    reg = (uint8_t)strtoul(command.getArgument("reg").getValue().c_str(), nullptr, 16);
    sda = (int8_t)strtol(command.getArgument("sda").getValue().c_str(), nullptr, 10);
    scl = (int8_t)strtol(command.getArgument("scl").getValue().c_str(), nullptr, 10);
    bus = command.getArgument("sys").isSet() ? I2CBusId::Sys : I2CBusId::User;
    if (addr < 0x08 || addr > 0x77) {
        serialDevice->println("ERROR: addr must be 0x08..0x77");
        return false;
    }
    return true;
}

uint32_t wireI2cReadCallback(cmd *c) {
    Command command(c);
    uint8_t addr, reg;
    I2CBusId bus;
    int8_t sda, scl;
    if (!wireI2cParseAddrReg(command, addr, reg, bus, sda, scl)) return false;
    serialDevice->println(
        "0x" + String(addr, HEX) + ":reg 0x" + String(reg, HEX) + " -> " +
        wire_i2c_read_reg(addr, reg, bus, sda, scl)
    );
    return true;
}

uint32_t wireI2cWriteCallback(cmd *c) {
    Command command(c);
    uint8_t addr, reg;
    I2CBusId bus;
    int8_t sda, scl;
    if (!wireI2cParseAddrReg(command, addr, reg, bus, sda, scl)) return false;
    uint8_t value = (uint8_t)strtoul(command.getArgument("value").getValue().c_str(), nullptr, 16);
    String result = wire_i2c_write_reg(addr, reg, value, bus, sda, scl);
    serialDevice->println(result.startsWith("OK") ? result : "ERROR: " + result.substring(5));
    return true;
}

/*********************************************************************
**  wire spi ...
**********************************************************************/
uint32_t wireSpiBeginCallback(cmd *c) {
    Command command(c);
    int sck = (int)strtol(command.getArgument("sck").getValue().c_str(), nullptr, 10);
    int miso = (int)strtol(command.getArgument("miso").getValue().c_str(), nullptr, 10);
    int mosi = (int)strtol(command.getArgument("mosi").getValue().c_str(), nullptr, 10);
    int cs = (int)strtol(command.getArgument("cs").getValue().c_str(), nullptr, 10);
    uint32_t freq = (uint32_t)strtoul(command.getArgument("freq").getValue().c_str(), nullptr, 10);
    if (freq == 0) freq = 1000000;

    if (!wire_spi_begin((int8_t)sck, (int8_t)miso, (int8_t)mosi, (int8_t)cs, freq)) {
        serialDevice->println("ERROR: open failed (need sck/miso/mosi/cs; bus may be taken)");
        return false;
    }
    serialDevice->println("OK SPI " + String(freq) + "Hz CS:" + String(cs));
    return true;
}

uint32_t wireSpiXferCallback(cmd *c) {
    Command command(c);
    String hex = command.getArgument("bytes").getValue();
    if (hex.isEmpty()) {
        serialDevice->println("ERROR: empty hex");
        return false;
    }
    serialDevice->println(wire_spi_transfer(hex));
    return true;
}

uint32_t wireSpiFlashIdCallback(cmd *c) {
    serialDevice->println(wire_spi_flash_detect());
    return true;
}

uint32_t wireSpiEndCallback(cmd *c) {
    wire_spi_end();
    serialDevice->println("SPI released");
    return true;
}

/*********************************************************************
**  wire jtag ...
**********************************************************************/
uint32_t wireJtagIdcodeCallback(cmd *c) {
    Command command(c);
    int tck = (int)strtol(command.getArgument("tck").getValue().c_str(), nullptr, 10);
    int tms = (int)strtol(command.getArgument("tms").getValue().c_str(), nullptr, 10);
    int tdi = (int)strtol(command.getArgument("tdi").getValue().c_str(), nullptr, 10);
    int tdo = (int)strtol(command.getArgument("tdo").getValue().c_str(), nullptr, 10);
    serialDevice->println(wire_jtag_read_idcode((int8_t)tck, (int8_t)tms, (int8_t)tdi, (int8_t)tdo));
    return true;
}

/*********************************************************************
**  wire la ...
**********************************************************************/
uint32_t wireLaCaptureCallback(cmd *c) {
    Command command(c);
    uint32_t res = strtoul(command.getArgument("res").getValue().c_str(), nullptr, 10);
    uint32_t depth = strtoul(command.getArgument("depth").getValue().c_str(), nullptr, 10);
    int pins[4];
    for (int i = 0; i < 4; i++) pins[i] = (int)strtol(command.getArgument("pin" + String(i + 1)).getValue().c_str(), nullptr, 10);
    serialDevice->println(
        wire_la_capture(res, depth, (int8_t)pins[0], (int8_t)pins[1], (int8_t)pins[2], (int8_t)pins[3])
    );
    return true;
}

uint32_t wireLaDumpCallback(cmd *c) {
    wire_la_dump();
    return true;
}

uint32_t wireLaStatusCallback(cmd *c) {
    serialDevice->println(wire_la_status());
    return true;
}

/*********************************************************************
**  wire cont ...
**********************************************************************/
uint32_t wireContTestCallback(cmd *c) {
    Command command(c);
    int pinA = (int)strtol(command.getArgument("pin_a").getValue().c_str(), nullptr, 10);
    int pinB = (int)strtol(command.getArgument("pin_b").getValue().c_str(), nullptr, 10);
    serialDevice->println(wire_cont_test((int8_t)pinA, (int8_t)pinB));
    return true;
}

/*********************************************************************
**  Registration
**********************************************************************/
void createWireUartCommand(Command *wireCmd) {
    Command wireUartCmd = wireCmd->addCompositeCmd("uart");

    Command beginCmd = wireUartCmd.addCommand("begin", wireUartBeginCallback);
    beginCmd.addPosArg("baud", "115200");
    beginCmd.addPosArg("rx", "-1"); // -1 = bruceConfigPins.uart_bus
    beginCmd.addPosArg("tx", "-1");

    Command sendCmd = wireUartCmd.addCommand("send", wireUartSendCallback);
    sendCmd.addBoundlessCommand("text");

    Command readCmd = wireUartCmd.addCommand("read", wireUartReadCallback);
    readCmd.addPosArg("timeout", "1000");

    wireUartCmd.addCommand("end", wireUartEndCallback);
    wireUartCmd.addCommand("status", wireUartStatusCallback);
}

void createWireI2cCommand(Command *wireCmd) {
    Command wireI2cCmd = wireCmd->addCompositeCmd("i2c");

    Command scanCmd = wireI2cCmd.addCommand("scan", wireI2cScanCallback);
    scanCmd.addPosArg("sda", "-1");
    scanCmd.addPosArg("scl", "-1");

    Command readCmd = wireI2cCmd.addCommand("read", wireI2cReadCallback);
    readCmd.addPosArg("addr");
    readCmd.addPosArg("reg");
    readCmd.addPosArg("sda", "-1");
    readCmd.addPosArg("scl", "-1");
    readCmd.addFlagArg("sys"); // target sys_i2c instead of i2c_bus

    Command writeCmd = wireI2cCmd.addCommand("write", wireI2cWriteCallback);
    writeCmd.addPosArg("addr");
    writeCmd.addPosArg("reg");
    writeCmd.addPosArg("value");
    writeCmd.addPosArg("sda", "-1");
    writeCmd.addPosArg("scl", "-1");
    writeCmd.addFlagArg("sys"); // target sys_i2c instead of i2c_bus
}

void createWireSpiCommand(Command *wireCmd) {
    Command wireSpiCmd = wireCmd->addCompositeCmd("spi");

    Command beginCmd = wireSpiCmd.addCommand("begin", wireSpiBeginCallback);
    beginCmd.addPosArg("sck", "-1");
    beginCmd.addPosArg("miso", "-1");
    beginCmd.addPosArg("mosi", "-1");
    beginCmd.addPosArg("cs", "-1");
    beginCmd.addPosArg("freq", "1000000");

    Command xferCmd = wireSpiCmd.addCommand("xfer", wireSpiXferCallback);
    xferCmd.addPosArg("bytes");

    wireSpiCmd.addCommand("flashid", wireSpiFlashIdCallback);
    wireSpiCmd.addCommand("end", wireSpiEndCallback);
}

void createWireJtagCommand(Command *wireCmd) {
    Command wireJtagCmd = wireCmd->addCompositeCmd("jtag");

    Command idcodeCmd = wireJtagCmd.addCommand("idcode", wireJtagIdcodeCallback);
    idcodeCmd.addPosArg("tck", "-1");
    idcodeCmd.addPosArg("tms", "-1");
    idcodeCmd.addPosArg("tdi", "-1");
    idcodeCmd.addPosArg("tdo", "-1");
}

void createWireLaCommand(Command *wireCmd) {
    Command wireLaCmd = wireCmd->addCompositeCmd("la");

    Command captureCmd = wireLaCmd.addCommand("capture", wireLaCaptureCallback);
    captureCmd.addPosArg("res", "1000000");
    captureCmd.addPosArg("depth", "2048");
    captureCmd.addPosArg("pin1", "-1"); // -1 pins reuse the Logic Analyzer menu's session pins
    captureCmd.addPosArg("pin2", "-1");
    captureCmd.addPosArg("pin3", "-1");
    captureCmd.addPosArg("pin4", "-1");

    wireLaCmd.addCommand("dump", wireLaDumpCallback);
    wireLaCmd.addCommand("status", wireLaStatusCallback);
}

void createWireContCommand(Command *wireCmd) {
    Command wireContCmd = wireCmd->addCompositeCmd("cont");

    Command testCmd = wireContCmd.addCommand("test", wireContTestCallback);
    testCmd.addPosArg("pin_a");
    testCmd.addPosArg("pin_b", "-1"); // pin_b < 0 tests pin_a against GND
}

static bool wireBw16ResolvePins(Command &command, int &rx, int &tx) {
    rx = (int)strtol(command.getArgument("rx").getValue().c_str(), nullptr, 10);
    tx = (int)strtol(command.getArgument("tx").getValue().c_str(), nullptr, 10);
    if (rx < 0) rx = bruceConfigPins.uart_bus.rx;
    if (tx < 0) tx = bruceConfigPins.uart_bus.tx;
    if (rx < 0 || tx < 0) {
        serialDevice->println("ERROR: UART pins not configured");
        return false;
    }
    return true;
}

uint32_t wireBw16PingCallback(cmd *c) {
    Command command(c);
    int rx, tx;
    if (!wireBw16ResolvePins(command, rx, tx)) return false;
    if (!BW16POC::begin(rx, tx)) {
        serialDevice->println("ERROR: BW16 UART open failed");
        return false;
    }
    String firmware;
    bool detected = BW16POC::ping(firmware);
    BW16POC::end();
    if (!detected) {
        serialDevice->println("ERROR: BW16 timeout/disconnected");
        return false;
    }
    serialDevice->println("OK: " + firmware);
    return true;
}

uint32_t wireBw16ScanCallback(cmd *c) {
    Command command(c);
    int rx, tx;
    if (!wireBw16ResolvePins(command, rx, tx)) return false;

    String bandName = command.getArgument("band").getValue();
    uint8_t band = 0;
    if (bandName == "24") band = 24;
    else if (bandName == "5") band = 5;
    else if (bandName == "dual") band = 0;
    else {
        serialDevice->println("ERROR: band must be 24, 5 or dual");
        return false;
    }

    if (!BW16POC::begin(rx, tx)) {
        serialDevice->println("ERROR: BW16 UART open failed");
        return false;
    }
    std::vector<BW16POC::ScanResult> results;
    String error;
    bool ok = BW16POC::scan(band, results, error);
    BW16POC::end();
    if (!ok) {
        serialDevice->println("ERROR: " + error);
        return false;
    }
    serialDevice->println("OK: " + String(results.size()) + " networks");
    for (const auto &network : results) {
        serialDevice->println(
            network.bssid + " ch=" + String(network.channel) + " rssi=" + String(network.rssi) +
            " sec=" + network.security + " ssid=" + network.ssid
        );
    }
    return true;
}

void createWireBw16Command(Command *wireCmd) {
    Command bw16Cmd = wireCmd->addCompositeCmd("bw16");

    Command pingCmd = bw16Cmd.addCommand("ping", wireBw16PingCallback);
    pingCmd.addPosArg("rx", "-1");
    pingCmd.addPosArg("tx", "-1");

    Command scanCmd = bw16Cmd.addCommand("scan", wireBw16ScanCallback);
    scanCmd.addPosArg("band");
    scanCmd.addPosArg("rx", "-1");
    scanCmd.addPosArg("tx", "-1");

    Command i2cCmd = bw16Cmd.addCompositeCmd("i2c");
    i2cCmd.addCommand("detect", wireBw16I2cDetectCallback);
    i2cCmd.addCommand("ping", wireBw16I2cPingCallback);
    i2cCmd.addCommand("info", wireBw16I2cInfoCallback);
    i2cCmd.addCommand("scan24", wireBw16I2cScan24Callback);
    i2cCmd.addCommand("scan5", wireBw16I2cScan5Callback);
    i2cCmd.addCommand("scandual", wireBw16I2cScanDualCallback);
    i2cCmd.addCommand("scanstatus", wireBw16I2cScanStatusCallback);
    i2cCmd.addCommand("count", wireBw16I2cCountCallback);
    Command recordCmd = i2cCmd.addCommand("record", wireBw16I2cRecordCallback);
    recordCmd.addPosArg("index", "0");
    Command recordRawCmd = i2cCmd.addCommand("recordraw", wireBw16I2cRecordRawCallback);
    recordRawCmd.addPosArg("index", "0");
    Command chunkCmd = i2cCmd.addCommand("chunk", wireBw16I2cChunkCallback);
    chunkCmd.addPosArg("offset", "0");
}

void createWireCommands(SimpleCLI *cli) {
    Command wireCmd = cli->addCompositeCmd("wire");
    createWireUartCommand(&wireCmd);
    createWireI2cCommand(&wireCmd);
    createWireSpiCommand(&wireCmd);
    createWireJtagCommand(&wireCmd);
    createWireContCommand(&wireCmd);
    createWireBw16Command(&wireCmd);
    // TODO(logic-analyzer): held back from this release; re-enable together with the
    // Logic Analyzer menu entry in WireToolsMenu.cpp:
    // createWireLaCommand(&wireCmd);
}
#endif
