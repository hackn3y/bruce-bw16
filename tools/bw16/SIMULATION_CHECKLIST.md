# Future bench checklist for the USB simulation menu

This is a plan only. Nothing here authorizes testing or enabling host mode.
The v0.9.3 app failed the no-PMIC-write preflight. Its inherited board
startup initializes the charger. Keep that image as a checkpoint only.
Use a separately verified and approved v0.9.4 simulation app on K268-B-02
only after confirming the installed v0.8.4 layout and backup.
Do not program the driver-check image or its CSV.
Keep the OTG and PMIC controls untouched. Leave the BW16 USB port and all
OTG adapters disconnected. Keep the validated I2C wiring unchanged.

## Before programming

1. Obtain explicit approval for the simulation test. Confirm the T-Embed
   CC1101 Plus, antenna variant and shield V1.1. Establish the normal
   manufacturer-supported data connection to the PC with no second USB
   power source. Do not experiment with battery wiring.
2. Have a known-good v0.8.4 app and a verified recovery connection ready.
   Identify the T-Embed serial port by disconnect/reconnect. Stop the
   monitor. Record the chip, bootloader, normal console and configuration.
3. Use esptool v5 in its normal environment. Replace PORT with the verified
   T-Embed port. These are examples for a later supervised session.

```text
esptool --chip esp32s3 --port PORT --after no-reset flash-id
esptool --chip esp32s3 --port PORT --before no-reset --after no-reset get-security-info
```

4. Stop on any mismatch, unexpected security restriction, encrypted flash,
   secure boot, or a capacity other than 16 MiB. Do not bypass protections.
   Export settings, LittleFS content and SD configuration separately.
   Save a private full-device backup and compare two complete reads.
   The installed firmware may program the charger when booted. For this
   no-write preflight, keep the board in its ROM loader between reads
   using esptool's --after no-reset option instead of booting the app.

```text
esptool --chip esp32s3 --port PORT --before no-reset --after no-reset read-flash 0x8000 0xC00 device-table.bin
esptool --chip esp32s3 --port PORT --before no-reset --after no-reset read-flash 0x0 0x1000000 before.bin
esptool --chip esp32s3 --port PORT --before no-reset --after no-reset read-flash 0x0 0x1000000 second-read.bin
```

5. Compare device-table.bin byte-for-byte with the simulation build's
   partitions.bin. Confirm a factory app at 0x10000 of size 0x470000,
   filesystem at 0x480000, working normal boot and no alternate launcher.
   Stop if different. Verify the published SHA-256 of the app file.
   The merged Bruce image includes padding over NVS. Never substitute
   a merged file for the app or write it over the existing configuration.

## Future simulation-only procedure

Only after those checks, prepare the PowerShell command with the actual
port, application offset and verified candidate. Stop for explicit
approval before executing. A normal app write necessarily erases the
affected app sectors. Never use whole-chip erase, force, a merged image
or an operation touching the partition table or filesystem.

- Confirm normal startup, serial console, settings, LittleFS and SD access.
  Stop immediately if storage is missing or setup asks to format anything.
  The v0.9.4 bench build disables the startup autoformat fallback.
- Open Wi-Fi → BW16 USB Test. Confirm USB HW locked and CDC reservation.
  Check that all labels fit, scrolling and Back work, and the mock owner
  starts free. SIM Connect → SIM PING → SIM INFO should show Ready.
- Run SIM Scan 5 GHz several times. Expect one simulated channel 161
  result. Verify SIM Cancel scan returns to Off. Reconnect, repeat the
  handshake, run SIM Disconnect and check Waiting. Check diagnostics and
  exit. Confirm mock entries never appear in the real scanner.
- Verify normal I2C scanner availability, PN532 detection with a known
  test tag, configuration persistence and normal USB console after reboot.
  Record results independently of the desktop tests.
- For rollback, first obtain separate authorization. The stable release
  resumes normal PMIC writes on boot. With matching table and bootloader,
  restore only the verified original application at its confirmed offset
  and verify the written bytes. Do not substitute a later rebuild.
  If normal boot fails, use the manufacturer's ROM download procedure.
  Stop if the board cannot be positively identified or the backup is
  uncertain. Keep the full dump private because it may contain credentials.

[Espressif esptool commands](https://docs.espressif.com/projects/esptool/en/latest/esp32/esptool/basic-commands.html)
describe flash ranges, verification and sector erasure.

## Physical host gate remains closed

Before considering a different hardware milestone require written board
guidance on VBUS routing, boost limits, isolation/backfeed, USB-C CC roles,
factory OTG behavior, cables and shield compatibility. Obtain separate
user approval after reviewing that evidence. This checklist contains no
physical host activation step.
