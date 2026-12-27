# v0.9.5 controlled USB host preparation

**Gate closed.** Windows exercised the physical BW16. The T-Embed did
not run host code. Do not connect its port to the BW16, a powered hub
or an external supply for this experiment. No PMIC writes, OTG boost,
eFuse changes, flash operations or changes to the I2C scanner.

## Windows observations

Windows enumerated one CH340 (1A86:7523). The
bridge uses pyserial at 115200 8N1 with DTR/RTS deasserted and links the
production C++ session and parser. It emits counts and elapsed times only.
The T-Embed serial port was not opened. The Windows driver replaces the
ESP-IDF transport in this test. It does not validate the ESP32 host stack.

From this directory on Windows with pyserial, matching architecture
Python and MinGW g++ on PATH, use a single known BW16 CH340 and no other
matching adapters. The VID/PID alone cannot identify a BW16. Close other
serial clients first. Do not run concurrent I2C scans.

~~~powershell
python -B run_usb_tests.py
python -B windows_serial.py
python -B windows_serial.py --unplug
~~~

The last command waits for a manual Windows-side unplug and reconnection.
The two complete runs measured command write to parsed END_SCAN. Read
limits are deliberate software fragmentation, not USB packet sizes.

| Request | Run 1 ms / records | Run 2 ms / records |
| --- | --- | --- |
| SCAN 24, 128-byte limit | 4453 / 2 | 4457 / 2 |
| SCAN 5, 7-byte limit | 4360 / 1 | 4355 / 0 |
| SCAN DUAL, 3-byte limit | 4578 / 3 | 4577 / 3 |
| Repeat SCAN 5, 128-byte limit | 4312 / 1 | 4311 / 1 |
| PING after cancellation | 4187 | 4179 |
| SCAN 5 after recovery | 4313 / 1 | 4310 / 1 |

Both dual scans completed in 125 nonempty reads. A valid zero-count end
marker is a completed scan. Run 1 used a coarse clock. Run 2 used
perf_counter and measured 8 ms PING and 5 ms INFO, both identifying
BW16_POC=0.8.1. The mock queues replies immediately, with no RF delay.
The real scans fit the 20 s deadline. Cancellation at about 250 ms closes
the local handle only. The synchronous companion finishes scanning before
servicing a new PING. The 20 s recovery handshake is necessary because
the normal 3 s handshake would expire. No companion changes were made.

After two observation windows without a removal event, the manual test
observed Windows removal, session Waiting/Removed, port reappearance,
a fresh session start after the bounded discovery window, PING/INFO
(8/5 ms), and a successful 4450 ms 5 GHz scan with one record. This
was an idle unplug. Mid-transfer unplug is covered by mocks only.

## Electrical decision

Target K268-B-02 external antenna T-Embed CC1101 Plus, internal battery,
nRF24 shield V1.1. [LILYGO's Plus notes](https://github.com/Xinyuan-LilyGO/LilyGoLib/blob/7217cf1b97147bef94c3949c130948981023d08a/docs/hardware/lilygo-t-embed-plus.md)
point to the [V1.0 24-07-29 base schematic](https://github.com/Xinyuan-LilyGO/T-Embed-CC1101/blob/702c292fe0cacee9d7938befa270f9813f1ef38b/hardware/T-Embed-CC1101%20V1.0%2024-07-29.pdf).
The FPC and radio shield sheets do not establish a revised USB power path.
This is the manufacturer's reference, not proof that the exact installed
SKU has identical parts fitted. Obtain revision and assembly confirmation.

- U1 A6/B6 D+ through R3 (27 ohm) to USB_DP / GPIO20.
  A7/B7 D- through R6 (27 ohm) to USB_DM / GPIO19. ED2 and ED3 protect
  the pair. Native data wiring makes the PHY plausible.
- A5 CC1 and B5 CC2 have R8 and R7 respectively, 5.1 kOhm to ground.
  These are sink terminations. No switchable Rp or PD role controller is
  evident. Two sinks do not establish a normal source/DFP attachment.
  Software selection of the S3 PHY cannot change those resistors.
  See [TI's CC guide](https://www.ti.com/lit/an/sdaa284/sdaa284.pdf).
- U1 A4/A9/B4/B9 share VBUS with U4 BQ25896 pin 1. ED1 is transient
  protection. Q1 by the battery connector is battery polarity protection.
  Neither isolates two VBUS sources. No separate upstream blocking switch
  is shown. The charger's internal reverse-blocking FET is part of its
  power path and does not certify external source isolation.
- U4 pin 8 OTG is pulled to VSYS via R13 (10 kOhm). The
  [BQ25896 datasheet](https://www.ti.com/lit/ds/symlink/bq25896.pdf)
  requires OTG_CONFIG, high OTG, absent input and suitable cell/temperature
  conditions. Its VBUS boost output shares the input net. A high pin
  alone does not imply active boost. Resetting the S3 does not establish
  the current PMIC state.
- [LilyGoLib Plus implementation](https://github.com/Xinyuan-LilyGO/LilyGoLib/blob/7217cf1b97147bef94c3949c130948981023d08a/src/LilyGo_T_Embed_Plus.cpp)
  uses PMU presence for hasOTG and delegates enableOTG to enableBoost.
  Its PMIC initialization also configures charging. The diagnostic does
  not call it. The factory UI and advertised output rating do not prove
  CC negotiation, data-host support or reverse isolation. The vendor
  cautions about default charging current without initialization. Treat
  power and charging limits as a separate prerequisite even for recovery.

**Independent power is insufficient to declare a safe connection.**
A compliant self-powered hub must avoid sourcing upstream and may require
host VBUS before signalling attach. A blocked VBUS line can therefore
prevent enumeration. A passive splitter, Y cable, ordinary breakout or
a charging-only data blocker cannot establish isolation or role handling.
See [USB-IF upstream back-voltage tests](https://usb.org/sites/default/files/USB-IFTestProc1_3.pdf).
A hub also needs host hub support, disabled in the current build.

## Proposed fixture and acceptance checks

1. Obtain LILYGO confirmation of actual CC circuitry, host data support,
   permitted battery-only operation, charger state, reverse-current limits,
   supported fixture and recovery. See [support questions](LILYGO_USB_INQUIRY.md).
   If the board requires physical host VBUS or a different CC termination,
   stop this independent-power plan. Do not spoof CC or bypass protection.
2. Prefer a documented, role-aware full-speed USB 2.0 test fixture with
   independent downstream current-limited power and no upstream VBUS
   source. Require explicit support for operation without host VBUS and
   correct device attach gating. A galvanically isolated repeater needs
   compatible power on both domains and may itself require upstream VBUS.
   No specific fixture has been qualified. An ordinary protected hub is
   unsuitable until upstream sensing, reverse blocking and hub support
   are verified. Never parallel PC data or power paths.
3. Equipment: documented passive Type-C measurement breakout exposing
   both CC pins, DMM, bidirectional current meter, isolated differential
   scope probes, CC/USB protocol analyzer, protected regulated downstream
   supply and dummy load. Characterize BW16 USB startup and scan peak
   current on a known host first. The kit drawing identifies U5 CH340C.
   Do not assume an alternate BW16 power pin isolates its USB rail.
4. Test the fixture alone with the T-Embed absent. Check unpowered
   continuity and polarity, then measure upstream open-circuit voltage,
   loaded leakage and transients across downstream on/off, attach, fault
   and reset. Verify reverse blocking in both directions on the fixture
   with dummy loads. Require no measurable upstream sourcing within
   calibrated resolution and compliance with vendor limits. A DMM alone
   misses transient backfeed. Never use resistance mode on a powered board.
5. With approval for measurements, observe the battery-only board through
   a passive high-impedance instrument with no VBUS source. Verify VBUS
   stays inactive through boot/reset and confirm CC behavior in both
   orientations. Check ground potential and power-off leakage on data
   and CC as well as VBUS. Remove inter-board I2C and auxiliary connections
   with power off to eliminate sneak paths. No external voltage into the
   T-Embed USB port. No probing of live fine-pitch pins.
6. Only after documented acceptance and separate explicit approval for
   firmware and physical host operation, the proposed topology is battery
   T-Embed to approved data fixture to CH340, with only the fixture's
   downstream side supplying BW16 power. Require valid CC and attach
   traces, no upstream current, appropriate data reference or true
   galvanic isolation, stable supply under load and no excessive heating.
   Stop on any unknown limit, unexpected voltage, reset, role conflict
   or failed teardown. No boost or PMIC writes are part of this plan.

## Locked ESP-IDF diagnostic

From usb_host_poc in an ESP-IDF 5.5.1 shell, use a fresh external build
directory and config. The original compile probe remains the default.

~~~powershell
$out = Join-Path $env:TEMP 'bw16-095-locked'
idf.py -B $out -D IDF_TARGET=esp32s3 -D "SDKCONFIG=$out/sdkconfig" -D SDKCONFIG_DEFAULTS=diagnostic.defaults -D BW16_DIAGNOSTIC=ON build
~~~

The minimal build links CDC-ACM 2.5.0, CH34x 2.2.1, host library, production
session and ST7789 diagnostics. Primary and secondary consoles are disabled.
No TinyUSB, USB serial driver or UART logger is required. GPIO43/44 are
shared with the nRF24 interface. Confirm shield rail and SPI chip-select
behavior before testing the screen. The screen has not been tested.
The compile switch selects the diagnostic, never permission to use USB.
Disassembly confirmed hardwareApproved returns zero. The only expected
screen at this checkpoint is HOST LOCKED / NO USB TEST.

The diagnostic app is 302688 bytes, SHA-256
`1f5fd90b972f4149c7d6361b9d7bd8e5361c4d15aae864ed0474c667284327a6`.
The build's own 1 MiB factory check is independent of Bruce. Never use
the generated flash recipe, partition table, bootloader or merged image.

For a future, separately reviewed build only, the owner must claim the
internal PHY exclusively. IDF starts the logical root port after driver
registration behind the closed hardware gate. This is distinct from
physical connector power. Expect CH340 discovery, PING/INFO, scan count,
removal, then RELEASED. Removal wait is bounded by a 45 s overall window.
A failed teardown must show RESET NEEDED. Desktop tests cover root-start
failure and resource release. No physical host result is claimed.
See [Espressif host documentation](https://docs.espressif.com/projects/esp-usb/en/latest/esp32s3/usb_host.html).

## Recovery gate

Before any flash approval, demonstrate manual ROM download entry and
exit with the original app, confirm manufacturer-approved programming
power conditions, recheck chip identity, security, backup hashes and
installed table. Only a reviewed app at factory offset 0x10000 within
0x470000 bytes is eligible. Preserve NVS and LittleFS at 0x480000.
A separate screen-only check should precede any host-enabled test.

If USB serial disappears, isolate the fixture and remove all peripheral
connections first. Use encoder center (GPIO0/BOOT) held through reset,
then release to enter ROM download mode. Use only the approved normal
programming connection after the power restriction is resolved. Confirm
the ROM device identity. Do not rely on runtime CDC restoration. Under
separate rollback approval, restore the verified v0.9.4a app only,
check the programmed digest and unchanged surrounding flash, reboot with
BOOT released and confirm console uptime and normal menus. If ROM access
fails, stop. Do not erase flash, alter eFuses or use the driver-check build.
See [Espressif USB recovery](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/api-guides/usb-serial-jtag-console.html).
