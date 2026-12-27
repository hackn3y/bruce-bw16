# v0.9.3 USB Flash Optimization and Runtime Readiness

Both experimental builds default to normal startup. The BW16 USB Test menu uses
the simulator. The driver-check binary is a size and link experiment only.
No physical mode is selectable. The stable v0.8.4 layout and v0.8.1
companion remain unchanged. See the [future bench checklist](SIMULATION_CHECKLIST.md)
and [previous integration notes](USB_INTEGRATION.md).

## Measured footprint

All byte counts use Arduino 3.3.9 / IDF 5.5.4, with CDC-ACM 2.5.0
and CH34x VCP 2.2.1 for the USB builds. The first two rows are previous
checkpoints. App sizes include headers and padding.

| Build | Static RAM | App bytes | Partition bytes | Free bytes |
| --- | ---: | ---: | ---: | ---: |
| v0.8.4 stable | 129832 | 4597472 | 4653056 | 55584 |
| v0.9.2 simulation | 129968 | 4639616 | 4653056 | 13440 |
| v0.9.3 simulation | 129848 | 4604656 | 4653056 | 48400 |
| v0.9.3 locked driver check | 129992 | 4672112 | 4849664 | 177552 |

The simulation uses 98.96% of its app slot and 27.45% of configured
flash. The driver check uses 96.34% and 27.85% respectively. The old
partition rejects the new driver app by 19,056 bytes. Keeping it while
achieving 100 KiB free would require another 121,456 bytes of savings.
Even stable has less than 100 KiB free.

### Linker findings

The v0.9.2 simulation retained 21,224 bytes of linked libusb sections.
A global polymorphic adapter kept its vtable reachable. Moving it into
a function-local static behind the factory brings the simulation down
to the same 3,270 bytes of PHY sections as stable. The menu shares one
callback and reuses its allocation. Its largest function shrank from
3,138 to 1,831 bytes. The whole simulation saves 34,960 bytes including
alignment and LTO effects.

The driver profile forces the factory symbol only. GCC noipa on the
always-false approval function keeps guarded methods measurable. The
ELF retains open, close, send, read, configuration, host install, CDC
client task and CH34x line coding. CDC install and CH34x open appear
in the map and can be inlined by LTO. The previous three-symbol probe
did not retain the complete lifecycle.

The driver map attributes 53,453 bytes to libusb text, IRAM and
flash-mapped read-only sections. The largest contributors were DWC host
controller (11,048), external hub (9,294), host library (7,993),
USB host core (6,678), enumeration (5,367), hub (4,451) and external
port (4,045). The named CDC open path was 2,384 bytes. Input section
and individual symbol measurements overlap. Name matches also include
TinyUSB functions in stable. Both stacks implement some CH34x handling.
The Arduino TinyUSB paths are shared with existing functionality.

The project already uses LTO and section garbage collection. USB
middleware explicitly selects -Os and limits managed driver logging
to errors. Prebuilt libraries retain their SDK configuration. Removing
external hub support would require a separately rebuilt SDK and would
not recover the required 121,456 bytes. No unrelated Bruce features
were removed. Active task stacks, transfer buffers and runtime heap
are outside the static RAM totals.

## Flash capacity and layout

[LILYGO lists 16 MB flash for the T-Embed CC1101 Plus](https://lilygo.cc/products/t-embed-cc1101-plus).
The local board JSON and both build profiles use 16 MiB (16,777,216 bytes).
That is the design capacity. The specific K268-B-02 chip and current
on-device partition table have not been read. Verify both before any
programming. Free file space on the device is unknown.

| Region | Stable / simulation offset and size | Driver-check offset and size |
| --- | --- | --- |
| Bootloader / table | 0x000000 / 0x009000 | unchanged |
| NVS | 0x009000 / 0x006000 | unchanged |
| Alignment gap | 0x00F000 / 0x001000 | unchanged |
| Factory app | 0x010000 / 0x470000 | 0x010000 / 0x4A0000 |
| LittleFS, label spiffs | 0x480000 / 0xB70000 | 0x4B0000 / 0xB40000 |
| Core dump | 0xFF0000 / 0x010000 | unchanged |

Both partition sets end at 0x1000000. Named partitions occupy 16,736,256
bytes (99.76% allocated). Filesystem allocation is not actual data usage.
All available space after the factory app belongs to the filesystem or
core dump. The check profile trades 192 KiB of filesystem allocation for
192 KiB of app capacity. That keeps the app start aligned, the core dump
intact and NVS at its original offset. The alignment gap before the app
cannot extend its end.

**Keep the original table for existing devices.** The check layout is
geometrically valid on the specified flash and is unsafe as an in-place
upgrade. Arduino LittleFS uses the spiffs partition label. Bruce
begin_storage in src/main.cpp formats on mount failure. Moving the start
can destroy settings, /bruce.conf, pin configuration and other files.
Backup SD copies independently. A merged image may also overwrite NVS
through padding. App-only replacement cannot change the installed table.
An eventual migration would need a verified full backup, filesystem export,
coordinated reinstall and restore, plus a tested rollback using the old
table and its matching filesystem. Neither migration nor rollback was run.

Neither layout has otadata or paired OTA slots. There is no standard
dual-slot OTA rollback. A separate launcher or OTA scheme may use an
entirely different table. Do not reuse its offsets or assume compatibility.
Recovery depends on ROM download access and verified backups. See the
[ESP-IDF partition guide](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/partition-tables.html).

## Build and checks

Use the existing pinned toolchains and managed components described in
[USB_INTEGRATION.md](USB_INTEGRATION.md). In the firmware repository,
populate managed_components in the IDF shell first. Run the remaining
commands in an Arduino PlatformIO environment with native g++ and Python.

```powershell
idf.py -C tools/bw16/usb_host_poc -D IDF_TARGET=esp32s3 build
python tools/bw16/run_usb_tests.py
pio run -e lilygo-t-embed-cc1101-bw16-usb
pio run -e bw16-driver-check
python tools/bw16/usb_footprint.py .pio/build/lilygo-t-embed-cc1101-bw16-usb/firmware.elf .pio/build/bw16-driver-check/firmware.elf
```

Use --nm with the Xtensa nm executable if it is outside PATH. Local
builds used PLATFORMIO_OFFLINE=1, --disable-auto-clean, populated caches
and a copy of the existing stable libdeps for the new check environment.
No framework update or project-wide optimization change is needed.

The experimental size validator reads partitions.bin and the padded
firmware.bin. It checks the IDF table checksum, bounds, overlap, unique
factory offset, actual app length, and 100 KiB minimum reserve for the
driver check. The board upload limits provide an earlier independent
ELF-size check. The app/chip percentage includes the application only.
The full chip also contains boot and storage regions. A successful link
or the presence of a binary alone does not establish a successful build.

## Ownership and recovery design

The tested usb_boot_policy.h is a decision model only. No RTC writes,
restart, GPIO ownership changes or runtime host entry were added.
A future port should consume a one-shot volatile request before Arduino
starts HWCDC. Normal boot, cold start, brownout, watchdog and unrecognized
resets always leave the hint cleared and select the normal console.
A deliberate software reset with the hint could enter an exclusive host
boot only after electrical sign-off and separate user approval. The real
approval constant is false and statically locked. The fake SDK exists
only in desktop tests.

The ESP32-S3 has a [shared internal PHY](https://docs.espressif.com/projects/esp-iot-solution/en/latest/usb/usb_overview/usb_phy.html).
In a future host-only boot, suppress USB Serial/JTAG CDC startup before
setup, route diagnostics away from the PHY, prevent TinyUSB, HID and
mass-storage activation, and require the arbiter's exclusive host lease.
An early framework hook or dedicated boot image will be needed. A menu
handler alone is too late. Keep I2C and ordinary Wi-Fi Scanner routing
independent from the USB session in either boot. No existing Bruce USB
service is silently assumed to cooperate with the new arbiter.

On normal shutdown cancel the session, close the device, uninstall CDC,
drain host events, uninstall the host and release ownership. An incomplete
teardown marks Recovery and prevents reuse. Host teardown has no proven
console restoration guarantee. Prefer a normal reboot after safe role
disconnection over switching a live console. Clear any request before
starting drivers so a crash cannot create a host reboot loop. No eFuse
change is required by this design. Live role switching, reset recovery
and the hardware approval path remain untested.

## Regression evidence

The native runner uses production C++ sources with assertions enabled.
test_ch340.cpp compiles the actual adapter against desktop fake SDK calls.
It exercises host, event-task and CDC failures, bounded TX timeout,
rejected PID, fragmented handshake, rapid detach/reattach, 100 lifecycle
cycles and host uninstall failure with recovery lockout. Scheduling is
deterministic, so it cannot establish FreeRTOS race freedom. Separate
tests cover 100 owner cycles, boot request consumption, 50 session cycles,
150 fragmented scans, parser validation, cancellation with delayed
responses, stale queued frames and the unchanged I2C protocol. The
companion has no transaction IDs, so arbitrary replay after a new command
remains indistinguishable. Size tests include exact fit, one-byte overflow,
the v0.9.2 oversize case, reserve boundaries, damaged tables, overlap and
undersized chip configuration.
