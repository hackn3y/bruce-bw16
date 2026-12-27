# Bruce BW16 I2C Scanner

## Experimental USB simulation

See [v0.9.5 physical host preparation](VALIDATION_095.md) for Windows
CH340 results, the locked ESP-IDF diagnostic and the electrical test gate.
No T-Embed host operation or flashing is authorized by that procedure.

[v0.9.4 and v0.9.4a hardware results](VALIDATION_094.md) cover the
simulation menu, shared-I2C gauge failure and recovery, scanner and NFC.
Use the [integration notes](USB_INTEGRATION.md), [partition analysis](USB_READINESS.md)
and [bench checklist](SIMULATION_CHECKLIST.md) for the experimental build.
Run `python -B tools/bw16/run_usb_tests.py` from the repository root with
a native C++11 compiler available. The [ESP-IDF POC](usb_host_poc_README.md)
and driver-check environment are compile checks only. The stable flashing
examples below do not apply to this checkpoint.

## Stable integration

This directory contains the BW16 v0.8.1 AmebaD Arduino firmware POC and protocol
tests used with Bruce's T-Embed CC1101 Plus scanner integration.

This fork is based on upstream Bruce **1.17** (baseline commit `2b6ba4d4`,
`1.17`) and adds the BW16 I2C scanner integration. Bruce v0.8.4 is compatible
with BW16 v0.8.1 protocol 8.

## Hardware

- Ai-Thinker BW16-Kit V1.2.
- LILYGO T-Embed CC1101 Plus.
- BW16 PA25 SCL -> T-Embed GPIO18.
- BW16 PA26 SDA -> T-Embed GPIO8.
- Common GND.
- Independent BW16 USB-C power.
- I2C address 0x2A.
- No GPIO43/44 BW16 wiring.

The T-Embed built-in nRF24 and PN532/battery peripherals must remain compatible
with Bruce's shared system I2C bus.

## Firmware compatibility

Protocol 8 is required for the BW16 v0.8.1 and Bruce v0.8.4 integration.
The v0.8.1 source is `BW16_POC_v0.8.1_I2C.ino`.

The v0.8.1 binary record layout is 64-byte-frame compatible and is not
compatible with protocol 7 or earlier.

## UART POC status

The separate line-oriented UART POC is experimental. It is **not** compatible
with simultaneous use of nRF24 shield pins that conflict with GPIO43/44 on
the T-Embed CC1101 Plus configuration. For the I2C scanner release, use GPIO18
SCL / GPIO8 SDA and do not use GPIO43/44 for BW16 communication.

## Build BW16

Use Arduino CLI and AmebaD 3.1.9:

```powershell
Set-Location ..\..
arduino-cli compile `
  --fqbn realtek:AmebaD:Ai-Thinker_BW16 `
  tools\bw16\BW16_POC_v0.8.1_I2C.ino
```

Upload to COM4:

```powershell
arduino-cli compile `
  --fqbn realtek:AmebaD:Ai-Thinker_BW16 `
  --upload -p COM4 `
  tools\bw16\BW16_POC_v0.8.1_I2C.ino
```

If `arduino-cli` is not on `PATH`, invoke the executable installed in its
package location, or add `arduino-cli` to `PATH`.

## Build Bruce

From the firmware repository:

```powershell
Set-Location .
pio run -e lilygo-t-embed-cc1101
```

## Flash Bruce

PlatformIO:

```powershell
pio run -e lilygo-t-embed-cc1101 -t upload --upload-port COM3
```

If `pio` is not on `PATH`, use:

```powershell
python -m platformio run -e lilygo-t-embed-cc1101
python -m platformio run -e lilygo-t-embed-cc1101 -t upload --upload-port COM3
```

Merged binary:

```powershell
python -m platformio pkg exec -p tool-esptoolpy -- esptool.py `
  --chip esp32s3 --port COM3 --baud 921600 write_flash 0x0 `
  .\Bruce-lilygo-t-embed-cc1101.v0.8.4.bin
```

Do not flash without hardware validation approval.

## Tests

Run the reproducible protocol test:

```powershell
python tools/bw16/test_bw16_protocol.py
```

The test is Python reference coverage and does not compile/link the production
Bruce C++ encoder/decoder.

## License and attribution

This directory is distributed within Bruce and retains the repository license
and upstream attribution. BW16/AmebaD-specific code should preserve Realtek,
Ai-Thinker and Bruce copyrights/licenses applicable to their source components.
