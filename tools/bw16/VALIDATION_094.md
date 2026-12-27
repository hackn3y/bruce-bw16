# v0.9.4 On-Device Simulation Validation

## v0.9.4a Battery Gauge Resilience — functional validation complete

The v0.9.4a gauge-fix application used the original partition layout. Both full backups,
the original recovery app and both simulation images passed SHA-256 checks.
Target identity, 16 MiB capacity, installed v0.9.4 digest and original table
matched before programming. Wrote 4,603,424 bytes at 0x10000. Esptool and
a separate device digest verified the app. Both regions outside sectors
0x10000 through 0x473FFF matched their pre-write digests before reset.
Bruce answered uptime at 00:00:07 after reboot.

The hashes below identify the preserved bench images. Before publication
the simulated network address and matching parser fixtures were replaced
with locally administered examples. The native suite passed again. The
fixture change was not flashed, so a rebuild can differ from the bench image.

All eight functional checks passed, including three power recovery cycles
and three reboots. The gauge retries once and marks failed reads unavailable.
About requests fresh readings on entry. Time to Empty alone can be N/A.
The unpowered BW16 still interferes with gauge availability on the shared
I2C bus. The software fix handles failed reads without correcting the electrical fault.

The T-Embed used ordinary USB serial for diagnostics. The USB menu used a
mock transport. Physical USB host communication with the CH340, USB-C
power delivery, role negotiation and OTG operation remain unverified.
Host initialization, OTG activation and PMIC writes stay disabled.

| Hardware check | Result |
| --- | --- |
| Application verification and console startup | PASS |
| BW16 disconnected | PASS. On internal battery, five About openings showed 100%, 1298 mAh remaining, 1300 mAh full and design, Discharging 1, 4.15 V. About requests fresh gauge data on entry and displays a snapshot while open. |
| BW16 connected without power | PASS for error handling. Gauge reads failed before any scan. About showed Charge N/A and Gauge data unavailable. |
| Independent power to both | PASS. T-Embed stayed on battery. After BW16 USB power was applied, About showed 99%, 1281 mAh remaining, 1300 mAh full and design, Discharging 1, 4.14 V. |
| Battery after repeated physical scans | PASS. Five scan/About cycles succeeded. Final 98%, 1271 mAh remaining, 1300 mAh full and design, Discharging 1, 4.13 V. See the separate active scan check below. |
| BW16 USB power disconnect and reconnect | PASS. All three cycles showed unavailable gauge data with BW16 power removed and valid readings after power returned. I2C wiring remained connected and the T-Embed stayed on battery without rebooting. |
| Multiple T-Embed reboots | PASS. All three restarts completed with normal startup, valid About readings and successful physical BW16 5 GHz scans. T-Embed on battery, BW16 independently powered. |
| Failed read and automatic recovery | PASS. Valid readings resumed on reopening About after powering BW16 without restarting the T-Embed or changing I2C wiring. Recovery time and live refresh were not measured. |
| BW16 I2C scan regression | PASS. User confirmed five successful physical 5 GHz scans. |
| PN532 tag regression | PASS. User confirmed tag detection, UID display and available gauge readings afterward. |
| About requested during an active BW16 scan | PASS at the UI level. BW16 0.8.1 acknowledged scan5. Generation 1 was active at 0.38 s, Select acknowledged by 0.72 s, still scanning at 4.69 s, complete at 5.05 s with one network. User reported 97%, 1256 mAh remaining, 1300 mAh full and design, Discharging 0, 4.20 V. Serial timestamps bracket the button command, not the gauge transaction. |

Loss of gauge availability followed BW16 power loss three times with
unchanged wiring and no scan required. This implicates the unpowered
peripheral or its power transition. The readings alone cannot identify
line loading, backfeeding, a timeout or a NACK. The fix handles the
failure and restores data on the next successful read.

## Original v0.9.4 simulation run

On 2026-12-26 the user approved the v0.9.4 simulation application only.
Programming and verification passed. Esptool wrote 4,602,608
bytes at 0x10000, erasing only app sectors 0x10000 through 0x473FFF.
Esptool verified the write. A second device digest matched the approved
app. Before reset, 0x0–0xFFFF and 0x474000–0xFFFFFF matched the preflight
backup, including NVS, partition table and LittleFS. After reset Windows
listed the same USB device. The user confirmed normal startup.
The USB console passed. The physical host and PMIC gates remain closed.
All 17 primary tests ran. Sixteen passed and Test 15 failed under one
power condition. Both follow-up checks passed on the installed image.

## Preflight record

| Check | Result | Evidence |
| --- | --- | --- |
| Branch and recovery release | PASS | feature/bw16-usb-otg at d2c51646, tag v0.8.4 |
| Windows target identification | PASS | USB Serial/JTAG 303A:1001, ESP32-S3 rev 0.2, 8 MiB embedded PSRAM |
| Physical capacity and security state | PASS | esptool 5.3.0 detected 16 MiB, secure boot and flash encryption disabled |
| Installed partitions and app | PASS | 3,072 bytes at 0x8000 match the original table. Bootloader and app match the v0.8.4 release byte-for-byte. |
| Two matching full flash reads | PASS | Two independent 16,777,216-byte captures, verified against the device and each other |
| v0.9.3 image integrity | PASS | SHA-256 matches checkpoint and esptool validated its ESP32-S3 image checksum |
| v0.9.3 physical host lock | PASS | Simulator only, no linked USB host install or physical factory in simulation ELF |
| v0.9.3 no PMIC writes | FAIL | Board initialization calls hal_pmic_init. Its operating point writes BQ25896 registers. Other inherited features have OTG control calls. Do not flash this checkpoint. |
| v0.8.4 local release recovery | PASS | Preserved merged release and extracted app. esptool image checksum and validation hash passed. |

The installed, release and simulation partition tables are identical.
The installed table describes
NVS at 0x9000 (0x6000), factory at 0x10000 (0x470000), spiffs-labelled
LittleFS at 0x480000 (0xB70000) and coredump at 0xFF0000 (0x10000).
The installed LittleFS allocation is unchanged. File contents were not
mounted or examined. The app begins at 0x10000 and fits below 0x480000.

Two identical full-flash backups and their checksum manifest remain private outside Git.
Large serial reads stalled. Esptool's read-only API resumed with smaller
blocks, verified each block and checked the entire capture against the
on-device flash digest for each pass. The two files also compared equal
byte-for-byte. The board remained in the RAM stub after backup.

## Candidate and recovery

The v0.9.4 simulation build passed. The application is 4,602,608 bytes
with 50,448 bytes free in the original 0x470000 factory partition.
The local table matches the release byte-for-byte. esptool 5.3.0
validated the ESP32-S3 image checksum and internal hash. ELF inspection
found the mock menu and production session and no BQ25896 implementation,
host install, physical factory or gauge design-capacity setter symbols.
The desktop PMIC callback test observed zero accesses. All native protocol,
parser, session, mock ownership, fake SDK and partition tests passed.
Build warnings included existing dependency LTO diagnostics. These
are software checks only. Individual bench results are recorded below.

| App-only file | SHA-256 |
| --- | --- |
| v0.9.3 checkpoint | `8261761dd05ab958303b62229581113b4c4486c59885fe73322824c276add2af` |
| v0.9.4 simulation candidate | `df061ff3363a1e1285c382ea48b6286a66950fa898f4a40fac3da3c2719e4d00` |
| v0.8.4 original recovery app | `a46ef91187bf7295dd2bceae6722ac3a0ea838e739b18b121287b7e5c8e4ce6f` |

The feature branch builds on v0.8.4 (d2c51646). Firmware artifacts stay outside Git.

The BW16_USB_POC guard selects the no-PMIC HAL even with PMIC_BQ25896
defined. It also skips BQ27220 design-capacity programming and the
startup LittleFS autoformat fallback. Gauge reads remain available.
Charger-specific actions and PMIC shutdown are unavailable in this
candidate. Normal application operation can still save settings. No
guarantee about electrical OTG state follows from a software lock.

The local validation-094 directory is outside Git. It contains the
untouched release copy and Bruce-v0.8.4-release-app.bin extracted
from its 0x10000 offset. Bruce-v0.8.4-rebuilt-reference.bin is a later
build with a different digest. Do not substitute it for the release.

See [the bench procedure](SIMULATION_CHECKLIST.md). Before programming,
verify the intended board, capacity, security status, partition bytes
and two full backup reads. Compare the installed app to the original
release and investigate differences. Retain private recovery copies.
Any further programming requires separate approval.
Only isolated app-sector programming is contemplated. Whole-chip erase
and merged images are excluded. Rollback also needs approval because
the normal v0.8.4 startup configures the PMIC.

## Test 15 investigation

The user reported no apparent physical battery abnormality. The BW16
remained connected to SDA/SCL and ground without independent power while
one USB cable was moved between boards. Shared bus interference is possible
but unconfirmed. On the unchanged firmware, readings appeared normal with
the BW16 disconnected. About opened slowly once and immediately thereafter.
The delay was not timed or traced. The connected comparison passed with
both devices powered. Interference from an unpowered BW16 remains a hypothesis.

The original gauge helper ignored I2C failures and read two bytes even
after a short transfer. Two empty reads (-1 each) become 0xFFFF, displayed
as 65535 mAh or 65.535 V. This is a reproducible failure mechanism. The
trigger, actual cell voltage and cause of the two different percentages
remain unverified. The old charging indicator inverted the DSG status bit.

The subsequently approved v0.9.4a build checks transfers, retries once and suppresses
invalid samples. It shows discharge status instead of claiming active
charging. Desktop gauge faults and the native suite passed. The original
table matched, image validation passed and 49,632 app bytes remain.
Bruce-v0.9.4-gauge-fix-app.bin SHA-256
`a27d4d4f5331b17a910267a27eeeabe9e42904784ba8630b25911bb02fbbc65e`.
Tests 16 and 17 passed on the original simulation image. The v0.9.4a
hardware results appear above. Require separate approval before any reflash.

## Interactive test log

Run one step at a time after approval and verified programming. Record
the observation and build hash before continuing. Do not infer hardware
results from a successful build or a desktop test.

| # | Check | Result | Expected observation |
| --- | --- | --- | --- |
| 1 | Bruce startup | PASS | User confirmed normal startup on the v0.9.4 simulation app |
| 2 | Existing Wi-Fi scanner | PASS | User confirmed the scan mode menu opened, scrolled and returned normally |
| 3 | BW16 USB Test | PASS | User confirmed menu labels fit, scrolling worked and USB HW locked showed PHY: CDC reserved |
| 4 | SIM Connect | PASS | User confirmed SIM: PING sent and the transition to SIM Handshake |
| 5 | SIM PING and INFO | PASS | User confirmed PONG OK, simulated firmware version 0.8.1 and SIM Ready |
| 6 | Simulated 5 GHz scan | PASS | User confirmed repeated scans each showed one simulated channel 161 result and returned to SIM Ready |
| 7 | SIM Cancel scan | PASS | User confirmed SIM: cancelled and return to SIM Off with the menu responsive |
| 8 | SIM Disconnect and reconnect | PASS | User confirmed recovery after cancellation, removal to SIM Waiting, reconnection to SIM Ready and a simulated channel 161 result |
| 9 | Diagnostics | PASS | User confirmed SIM owner: host and reported SIM open 9 err 0. |
| 10 | Wi-Fi menu return | PASS | User confirmed responsive navigation back to Wi-Fi and original scanner modes without simulated results. |
| 11 | Physical BW16 I2C | PASS | User confirmed real 5 GHz results, network details and rescan over I2C. Network count not reported. |
| 12 | Native ESP32 only | PASS | User confirmed native 2.4 GHz scan, network details and rescan. Physical BW16 removal was not tested. |
| 13 | NFC | PASS | User confirmed repeated PN532 test-tag detection and UID display with responsive controls. |
| 14a | nRF24 | PASS | User confirmed the spectrum check passed. |
| 14b | CC1101 | PASS | User observed the trace near −80 dBm and confirmed normal exit without errors. Receiver sensitivity was not tested. |
| 15 | Battery | FAIL | Initially 97%, 1259/1300 mAh, design 1300, charging 1. After USB reconnection, main 100%, About 98%, 1274 mAh, full and design 65535, charging 0. Voltage 4.21 V with a transient display near 65 V. |
| 15A | Battery with BW16 disconnected | PASS | User reported normal readings, slower first About open and immediate subsequent opens. Exact readings not recorded. |
| 15B | Battery with BW16 connected and independently powered | PASS | User confirmed a pass with both devices powered. |
| 16 | Reboot and persistence | PASS | User confirmed normal restart, retained settings, USB Test menu and normal battery readings. |
| 17 | Normal USB serial | PASS | Matching T-Embed USB identity at 115200 baud. Two uptime requests returned 00:02:58 and 00:02:59 with DTR and RTS deasserted. |
