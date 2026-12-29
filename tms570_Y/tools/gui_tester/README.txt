Miaoyue CAN/RS422 Payload Tool

Purpose

This tool is the Windows GUI companion for the Miaoyue payload project. It replaces
the old SPI1/SPI2 FPGA tester workflow with:

  CAN Remote/Telemetry: send Miaoyue remote-control commands and inspect telemetry.
  RS422 Downlink/Upgrade: inspect RS422 data-transfer frames and prepare APP upgrade frames.

Build

  powershell -ExecutionPolicy Bypass -File .\tools\gui_tester\build.ps1

Run

  .\tools\gui_tester\gui_tester.exe

Local self-test, no hardware required

  .\tools\gui_tester\gui_tester.exe selftest

RS422 downlink boundary checks on the target board

  .\tools\gui_tester\gui_tester.exe dt-boundary-smoke <app-uart> <rs422> 921600 0
  .\tools\gui_tester\gui_tester.exe dt-boundary-smoke <app-uart> <rs422> 921600 882
  .\tools\gui_tester\gui_tester.exe dt-boundary-smoke <app-uart> <rs422> 921600 883
  .\tools\gui_tester\gui_tester.exe dt-boundary-smoke <app-uart> <rs422> 921600 884

These checks validate no output for an empty pending queue, exact 882/883-byte
payloads, 884-byte splitting into 883+1, 0xAA padding, checksum, frame sequence,
and record reconstruction across frames.

Bounded TC-02 through TC-06 CAN command/telemetry check

  .\tools\gui_tester\gui_tester.exe rc-smoke

This command verifies CAN command parsing and telemetry readback only. It does not
claim physical RF power, frequency, channel routing, TK8710, or load verification.

Headless board rerun for report hardware scenarios

  .\tools\gui_tester\gui_tester.exe failed-smoke COM47 COM6 921600

This runs CAN error injection, command, telemetry, register, pressure, UART, and
RS422 data-transfer scenarios. Reset, rollback, and OTA Flash transitions remain
separate recovery-controlled tests.

RS422

The RS422 COM dropdown automatically enumerates Windows serial ports. The default
baud rate is 921600, 8N1. The GUI keeps the existing report/progress/log shell and
uses it for Miaoyue RS422 downlink and APP upgrade preparation.

Downlink frames are fixed at 896 bytes. Bytes W12 through W894 directly carry up
to 883 bytes of the record stream; unused bytes are 0xAA. The frame counter is
24-bit and W895 is the low 8 bits of the sum of W4 through W894. Downlink frames
do not contain the legacy 512-byte SPI2 frame.

The upload direction also uses 896-byte frames, but its payload remains the
separate 884-byte W11 through W894 layout.

APP upgrade input is a .bin file containing raw APP payload bytes: exactly
the bytes carried in data frames after the metadata frame. The GUI does not parse
.out or Intel HEX files. Set the entry address field to the APP entry address that
will be written into upgrade metadata; its default is 0x00020020.

Generate the GUI upgrade payload with:

  powershell -ExecutionPolicy Bypass -File .\scripts\build-combined-image.ps1 -Product MiaoyueAppB

Then select .\combined\MiaoyueAppB_app.bin in the GUI while AppA is running (or
the AppA file while AppB is running). The adjacent metadata supplies the entry
address; the APP rejects an image linked for the active or wrong target slot.

CAN

CAN command and telemetry support uses Miaoyue CAN/RS422 protocol packing. The
GUI keeps CAN send/receive behind a USB-CAN adapter boundary and loads the
vendor JTool CAN DLL at runtime. The checked-in 32-bit jtool.dll must provide
CANStart, CANSend, CANRegisterRecvCallback, and JCANSetNominalSpeed exports.
