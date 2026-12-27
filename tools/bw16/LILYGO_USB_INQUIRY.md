# USB host support for K268-B-02

Hello LILYGO Support,

I have a T-Embed CC1101 Plus external antenna version (SKU K268-B-02)
with an internal battery, nRF24 shield V1.1 and BQ25896 PMIC. The official
factory firmware shows an OTG option. I would like to connect a CH340
USB serial device. Could you confirm the following for this hardware revision?

1. Does the USB-C port support ESP32-S3 USB host data, and what exactly
   does the factory OTG control enable?
2. How is battery-derived 5 V routed to connector VBUS? What current limit,
   reverse-current protection and external-power restrictions apply?
3. How does the board negotiate the USB-C source role on CC1/CC2?
4. What manufacturer-supported boost enable and shutdown sequence, GPIO
   controls and PMIC prerequisites apply? Is the shield compatible?
5. Which USB-C host adapters or cables are supported, and how should the
   board return to normal USB programming and charging mode?
6. Does K268-B-02 populate the V1.0 drawing's fixed 5.1 kOhm CC pull-downs
   R7/R8 and OTG pull-up R13? Is battery-only host data supported without
   boost or upstream VBUS using a separately powered, reverse-blocked
   fixture? Please specify any approved fixture, required VBUS sensing,
   leakage limits and safe charging conditions without PMIC programming.

A revision-specific schematic, example or factory implementation reference
would be appreciated. Thank you.
