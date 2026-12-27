# v0.9.1 USB Session POC

See [v0.9.2 Full Bruce USB Integration POC](USB_INTEGRATION.md) for
the full build, cancellation changes, ownership and image checks.

The stable baseline is Bruce v0.8.4 with BW16 v0.8.1. I2C operation and
PN532 tag detection are physically validated per the project owner.
USB electrical feasibility remains open. Both USB targets are build-only.
Neither installs the host, drives VBUS, changes PMIC settings or opens a device.

## Reproduce from tools/bw16

Run in an ESP-IDF 5.5.1 PowerShell environment with Xtensa
esp-14.2.0_20241119. Verify that the compiler installation includes
libexec/gcc/xtensa-esp-elf/14.2.0/cc1.exe and cc1plus.exe. The original
machine required extracting the matching SHA-256 verified Espressif archive
outside the repository and putting its bin directory first on PATH.

```powershell
idf.py -C usb_host_poc -D IDF_TARGET=esp32s3 build
```

Keep usb_host_poc/dependencies.lock. IDF resolves CDC-ACM 2.5.0 and
CH34x VCP 2.2.1 into ignored managed_components. Both components use
Apache-2.0. Review notices before redistribution. The IDF 5.5.1 built-in
USB library satisfies the host dependency. The parser and session are
compiled. Both probes force references to usb_host_install,
cdc_acm_host_install and ch34x_vcp_open without invoking them.
Verify each ELF with xtensa-esp-elf-nm. Unused session code may be removed
by the linker. Native tests execute that code.

The local v0.9 checkpoint is outside Git as v0.9-checkpoint.bin, SHA-256
`9C2F05E0BD9249F988F9A5D32612B22DBEBC7F85F1BF0C9A87245F2B5D58C493`.
Keep build products and downloaded toolchains outside Git.

### Native tests

Use Windows g++ with assertions enabled and Python 3.

```powershell
g++ -std=c++11 -Wall -Wextra -Werror usb_serial_parser.cpp test_usb_serial_parser.cpp -o "$env:TEMP/bw16-test.exe"
if ($LASTEXITCODE -eq 0) { & "$env:TEMP/bw16-test.exe" }
g++ -std=c++11 -Wall -Wextra -Werror usb_serial_parser.cpp usb_session.cpp test_usb_session.cpp -o "$env:TEMP/bw16-session.exe"
if ($LASTEXITCODE -eq 0) { & "$env:TEMP/bw16-session.exe" }
python test_bw16_protocol.py
```

All three passed. MockUsb drives the production session and parser through
50 start/stop cycles with 150 one-byte-fragmented scans, plus removal,
reconnection, unexpected order, cancellation, malformed input, missing
completion, capacity, configuration/read failure and timeout cases.

### Session contract

Inject a Bw16Transport that outlives Bw16Session. No physical adapter is
provided. Use one owner task and nonblocking transport operations. Call
start(now), then poll(now) regularly with wrapping uint32_t milliseconds.
A transport must report removal even for a rapid detach/reattach, flush
stale input on close, and support end after a partial begin.

- Disabled → Initializing → Waiting (10 s for 1A86:7523).
- Connecting allows 3 s each for open, PING and INFO. Configure 115200
  8N1. Require PONG and INFO with BW16_POC=0.8.1.
- Connected accepts scan(now, buffer, capacity). Keep the buffer alive
  until completion or cleanup. Scanning has a fixed 20 s deadline including
  the companion's 15 s scan wait. SCAN_BEGIN 5 must precede NET records.
  END_SCAN must match the accepted count. Publish only after returning
  to Connected. Partial buffer contents are invalid on failure.
- Removal closes the device and returns to Waiting for a fresh handshake.
  Timeout, overflow, capacity, protocol or transport errors release resources
  and enter Error. Call start again to retry. cancel and stop synchronously
  pass through Disconnecting to Disabled. Cancellation is local. The companion
  has no serial abort command or transaction ID.

Checked against BW16_POC_v0.8.1_I2C.ino processInterface, processCommand,
runScan and base64Encode. Commands end in LF. CRLF responses, startup text
and SCAN_DIAG lines are supported. A hidden SSID leaves a trailing space
before the newline. The parser validates canonical Base64 up to 32 decoded
bytes. The inspected Ameba header defines WL_SSID_MAX_LENGTH as 32 and
the companion reserves one byte for NUL, limiting it to 31 bytes. Embedded
NULs cannot round-trip through strlen. No companion changes were made.

Parser policy accepts RSSI from -127 through 0, channels 1–14 and common
5 GHz 20 MHz primary channels with matching band tokens. The companion's
band filter is broader (channel >= 36 for 5 GHz). Unexpected channel plans
need review. Repeated SSIDs retain separate BSSIDs. Line parsing reports
events, while ordering and deadlines belong to the session.

## Isolated Bruce Arduino feasibility

Build the standalone target first to populate managed_components. In a
PlatformIO shell with Bruce's packages already installed, run

```powershell
$env:PLATFORMIO_OFFLINE = '1'
pio run -d usb_arduino_probe
```

The offline setting avoids the Python package refresh that failed locally.
The probe reuses Bruce's esp32s3 board JSON, variants, qio_opi memory,
PSRAM and USB flags. The source filter excludes the companion sketch from
compilation even if PlatformIO reports sketch conversion. The probe passed
with pioarduino 55.3.39, Arduino 3.3.9 and framework libraries
5.5.4+sha.735507283d (esp_idf_version.h reports 5.5.4).

The SDK supplies usb/usb_host.h and libusb.a. The probe adds
usb/cdc_acm_host.h and usb/vcp_ch34x.h using the include, interface,
private_include and include/esp_private directories in platformio.ini.
It builds the four CDC host C sources and usb_host_ch34x_vcp.c directly.
CDC 2.5.0 requires IDF >=5.0. CH34x 2.2.1 accepts CDC ^2.1.0.
The target PID is CH340_PID_1 (7523), distinct from CH340_PID (7522).

Both ELF symbol checks passed. No framework upgrade is required for this
probe. Keep a separate experimental environment until the full Bruce link,
memory use, runtime ownership and electrical design are validated.

### USB ownership

Arduino HardwareSerial.h maps USB_MODE=1 with CDC on boot to HWCDCSerial
(USB Serial/JTAG), despite the board INI comment. Bruce also contains
TinyUSB device users including mass storage and HID. The ESP32-S3's
[shared internal PHY](https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_overview/usb_phy.html)
allows one controller at a time. Host mode would displace the normal
console and must exclude TinyUSB device services. Keep logs off that port
during any future role change.

[IDF host lifecycle](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/peripherals/usb_host.html)
supports closing devices, uninstalling clients, draining host events until
all devices are freed and uninstalling the host. The 5.5.1 source releases
the PHY. This does not establish Arduino console restoration or PC
re-enumeration. No permanent eFuse change is required for the software
approach. Treat seamless return as unverified and plan to test normal
boot recovery separately once electrical questions are resolved.

See [the unsent support inquiry](LILYGO_USB_INQUIRY.md).
