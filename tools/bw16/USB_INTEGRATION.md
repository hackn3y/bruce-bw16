# v0.9.2 Full Bruce USB Integration POC

Historical results. See [v0.9.3 readiness and capacity](USB_READINESS.md)
for the current profiles and [simulation checklist](SIMULATION_CHECKLIST.md).

This is a simulation and compile checkpoint. The Wi-Fi Scanner continues to
use its existing native ESP32 and BW16 I2C backends. The new BW16 USB Test
entry is a sibling under Wi-Fi in the experimental environment only.
Do not use this build to infer USB-C electrical compatibility. The support
questions remain in [the manufacturer inquiry](LILYGO_USB_INQUIRY.md).

## Local results

Both PlatformIO environments passed. Their 64 dependency graph entries
matched. The experimental build compiled nine additional source files.

| Bytes | Stable | Experimental mock | Change |
| --- | ---: | ---: | ---: |
| Static RAM | 129832 | 129968 | +136 |
| PlatformIO flash usage | 4596934 | 4639074 | +42140 |
| Application binary | 4597472 | 4639616 | +42144 |
| Factory partition free | 55584 | 13440 | -42144 |

The final ELF contains the production session and simulation menu.
The forced physical entry points were verified in the separate link
check only. The stable ELF contained neither the entry points nor
the experimental menu. The merged mock image passed verify_usb_image.py.

- Local file `Bruce-lilygo-t-embed-cc1101.v0.9.2-usb-poc.bin`, 4705152 bytes
- SHA-256 `f4c1ab17da21ef63d89b897fc964226660a3a28ad7936373d3490295eadfdd0a`

The native runner passed the existing protocol and parser tests, 50
session cycles with 150 fragmented scans, 100 ownership/lifecycle cycles,
disconnect, reconnect, async fault, late response and stale input tests.
The image checker rejected the oversized forced-link build. No firmware
was flashed, and no real driver callbacks or on-screen layout were tested.

## Build inputs

From the firmware repository root, use ESP-IDF 5.5.1 with the
esp-14.2.0_20241119 compiler to populate the component cache.

```powershell
idf.py -C tools/bw16/usb_host_poc -D IDF_TARGET=esp32s3 build
```

The IDF component manager reads main/idf_component.yml and dependencies.lock
inside usb_host_poc. Retain the lockfile. A fresh cache needs registry
access. Keep the complete managed_components directories including their
license files locally. Do not add these downloaded directories to Git.

Both components are Espressif esp-usb releases under Apache-2.0.

| Component | Version | Upstream source and license |
| --- | --- | --- |
| usb_host_cdc_acm | 2.5.0 | [CDC-ACM](https://github.com/espressif/esp-usb/tree/a3f09cbb6e789a9628b0f2cdac2e7a662db9dd98/host/class/cdc/usb_host_cdc_acm) |
| usb_host_ch34x_vcp | 2.2.1 | [CH34x](https://github.com/espressif/esp-usb/tree/1a7c5aa53c24f927cded80a9ea9a5f6a051dabcc/host/class/cdc/usb_host_ch34x_vcp) |

Preserve upstream copyrights, notices and Apache-2.0 terms with any
redistribution. This local checkpoint has no redistribution approval.
The host library itself comes from the installed SDK.

Use the existing Bruce PlatformIO installation with pioarduino 55.3.39,
Arduino 3.3.9 and framework libraries 5.5.4+sha.735507283d. For the
native tests put a desktop g++ on PATH. Run the builds sequentially.

```powershell
python tools/bw16/run_usb_tests.py
pio run -e lilygo-t-embed-cc1101
pio run -e lilygo-t-embed-cc1101-bw16-usb
```

The stable environment does not require the first IDF step. The local run
used PLATFORMIO_OFFLINE=1 with populated packages, a copy of the stable
libdeps cache under the experimental environment name, and a separate
PLATFORMIO_BUILD_DIR=.pio/stable092 for the stable build. Fresh PlatformIO
installs need network access and the normal Bruce submodules. Bruce's
upstream floating Git dependencies are outside the USB component lock.

The experimental INI inherits the board flags and source filter, adds
BW16_USB_POC, reuses the parser and session, and builds four CDC source
files plus the CH34x C source. Normal LTO removes unreachable physical
driver paths. A separate full link check forced three entry points using
the following additional linker flags. For a repeat, set PLATFORMIO_BUILD_FLAGS
in a separate shell and build only the ELF target, never a deployable image.

```powershell
$env:PLATFORMIO_BUILD_FLAGS = '-Wl,-u,usb_host_install -Wl,-u,cdc_acm_host_install -Wl,-u,ch34x_vcp_open'
pio run -e lilygo-t-embed-cc1101-bw16-usb -t .pio/build/lilygo-t-embed-cc1101-bw16-usb/firmware.elf
```

The first forced link passed symbol inspection for all three functions.
Its app binary was 4,660,400 bytes, exceeding the 0x470000 factory
partition by 7,344 bytes. The board's original size report used the entire
16 MiB chip as denominator. The experimental environment now limits
maximum_size to the factory allocation. Future physical integration
needs a separate flash budget and runtime heap measurements.

Check the final default build from the repository root. Substitute your
actual stable directory if using a separate PLATFORMIO_BUILD_DIR.

```powershell
python tools/bw16/verify_usb_image.py .pio/build/lilygo-t-embed-cc1101 .pio/build/lilygo-t-embed-cc1101-bw16-usb Bruce-lilygo-t-embed-cc1101-bw16-usb.bin
```

## Mock menu

Select SIM Connect, SIM PING, SIM INFO, then SIM Scan 5 GHz. Connect starts
the actual session and sends PING to MockUsb. PING consumes PONG and sends
INFO. INFO consumes the version and enters Ready. The simulated scan
uses a fixed record and short reads. SIM Cancel scan interrupts a fresh
scan after the first fragment. SIM Disconnect exercises removal. Select
Connect to start again. Back destroys the session and releases mock state.
Select USB HW locked for the board reservation or the state row for the
mock owner. Diagnostics shows starts and the numeric fault enum in
usb_session.h. The mock clock advances on user actions. No results enter
the production cache. Short ASCII labels use Bruce's themed scrolling
submenu and displayInfo. The [v0.9.4 bench run](VALIDATION_094.md)
confirmed menu layout, navigation and simulated session controls.

## Physical adapter and ownership

The adapter is private to ch340_transport.cpp. Both factory and begin
require bw16HardwareValidated, statically locked false. No caller selects
the adapter. Its host configuration also sets root_port_unpowered.
No port power request, PMIC operation, eFuse operation, DTR or RTS request
was added. Future electrical review and explicit user approval are both
required before any hardware experiment.

The adapter expects a single dedicated session task. The host task handles
library events. CDC uses its own client task in these SDKs. Device discovery
matches 1A86:7523. The open attempt uses 100 ms, TX accepts at most
64 bytes with a 150 ms driver timeout, and a single-producer 4 KiB stream
buffer handles fragmented RX without waiting. Overflow fails the session.
Control transfers use driver-defined bounds. This interface is unsuitable
for the UI thread. Driver installation, close and teardown have internal
locks whose timing has not been measured.

On removal the callback latches a notification. Only the owner closes
the device. On shutdown it uninstalls CDC, asks the event task to free
devices, waits up to two seconds for the task to signal completion,
then uninstalls the host and releases local buffers. Failed teardown
reserves Recovery and retains resources that callbacks might still use.
Treat this as reboot-required. This path has compile evidence only.

UsbOwner models exclusive Console, TinyUsb, Hid, Host and Recovery states.
HID is a TinyUSB function, represented separately to test conflicts.
The board reservation starts at Console. The simulation has a separate
owner and cannot release it. Existing Bruce services are unchanged and
do not participate in this new arbiter. Before opening the gate, every
device entry point must cooperate or a separate boot mode must exclude
all device services. Never interpret Free as proof of restored console.

The board uses ARDUINO_USB_MODE=1 with CDC on boot. Arduino 3.3.9 maps
Serial to HWCDCSerial. HWCDC::end disables interrupts, removes buffers
and clears Arduino peripheral-manager USB pin claims. HWCDC::begin sets
up those claims again. IDF usb_serial_jtag_driver_uninstall applies to
its own installed driver and is not a substitute for HWCDC::end.
Bruce mass storage, clicker, HID typing and U2F contain USB.begin calls.
Arduino ESPUSB::begin starts TinyUSB, with no matching ESPUSB::end
in this core. Ending a device function does not establish PHY release.

Espressif documents the [shared internal PHY](https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_overview/usb_phy.html)
and [host teardown](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/peripherals/usb_host.html).
Neither establishes live restoration of Arduino CDC, PC enumeration or
flashing. A future one-shot boot mode is the conservative fallback.
Consume and clear a volatile request before initializing any stack,
skip CDC and TinyUSB in that boot, and default to normal boot on reset.
Return to normal boot only after electrically safe disconnection. Verify
console, bootloader recovery and normal USB device behavior separately.
No boot transition or persistent configuration is implemented here.

## Cancellation and companion limits

BW16 v0.8.1 reads a command through LF and executes runScan synchronously.
It may spend 15 s scanning before SCAN_BEGIN. The session permits 20 s.
There is no cancel command or wire transaction ID. A cancelled session
closes and clears its local buffers. On restart after an interrupted scan,
the same session discards the abandoned response until the companion
processes PING, then requires INFO. The PONG wait in this case allows 20 s.
Before another scan the session drains idle input, rejects unsolicited
records or incomplete lines, and fails closed if the drain limit is reached.
Results are valid only on successful completion with matching END_SCAN count.

This depends on a single ordered serial producer. A replay arriving after
the fresh command can be indistinguishable from a real response. A future
companion protocol needs echoed request IDs and remote cancellation.
The 32-byte companion SSID buffer reserves a terminator, giving 31 captured
bytes. The parser supports 32 decoded bytes. Neither the v0.8.1 companion
nor the I2C protocol has been changed.

## Future shared scanner design

Keep bw16_scanner_menu.cpp as the presentation layer. Introduce a provider
interface with capabilities, start(mode, generation), poll, cancel and
takeResults. Map native Wi-Fi, BW16Scanner and Bw16Session into it.

- Use one result record with raw SSID bytes and length, BSSID, channel,
  RSSI, security, band, source and transport. Convert to GuiNetwork once
  at presentation. Preserve hidden names and distinct BSSIDs.
- Advertise native 2.4 GHz, I2C 2.4/5/dual and USB 5 GHz. Combined mode
  runs native 2.4 plus one selected BW16 provider. Retain native results
  on BW16 failure and show a partial-result warning.
- Normalize progress as idle, waiting, scanning, reading, complete,
  cancelled or failed. Distinguish removal, timeout, protocol, capacity,
  incompatible firmware and transport faults.
- Increment a local generation on start and cancel. Preserve I2C transaction
  and generation checks. Suppress old completions before publishing an
  immutable result snapshot. USB still needs its ordered handshake.
- Sort once by descending RSSI with BSSID as a tie-breaker. Keep the same
  snapshot and selection for details/back. Rescan replaces it only after
  completion. Show the provider transport instead of hardcoding I2C.
  Cancellation stops local polling and invalidates partial results.
