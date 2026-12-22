TMS570 SPI1/SPI2 Combined GUI Tester v0.3

ROOT APP 1.0.3 (2026-11-25, section 1.3, 122-byte telemetry, EB 90 header)

  ROOT production: SPI1 SLAVE mode 0; SPI2 MASTER mode 0.
  ROOT test:       SPI1 SLAVE mode 0; SPI2 SLAVE mode 0.
  Both profiles:   continuous 122-byte SPI1 transfers; full 512-byte SPI2 frames;
                   8-bit MSB first; LIN UART, COM6 / 115200 / 8N1 by default.
                   Flow control, DTR and RTS are off.
  Production SPI2: 80 MHz / 157 = 509.554 kHz (512 kHz target), CS0 active low.
  ROOT test uses SPI2 DMA and the adapter supplies its clock; the master divider
  does not set the slave test clock. Both profiles use standard Mode 0.
  CMD_09 ON remains enabled across empty queues; later data sends automatically.
  CMD_09 OFF stops transmission. An empty queue does not emit empty frames.
  Explicit queue clear or board initialization also leaves transmission OFF.

The profile selector defaults to ROOT production (SPI2 MASTER). The bundled
JTOOL SDK is master-only, so production SPI2 capture stays blocked. Select ROOT
test (SPI2 SLAVE) explicitly to enable the separate SPI2 adapter and monitor.
That selection alone does not authorize clocking: fresh LIN UART proof is
required before adapter open and before EVERY SPI2 transaction. The test_spi raw
application is a different protocol and is rejected. UART QUEUE remains available
in both ROOT profiles.

Build and local verification

  powershell -ExecutionPolicy Bypass -File .\tools\combined_spi_gui_tester\build.ps1
  .\tools\combined_spi_gui_tester\combined_spi_gui_tester.exe selftest

build.ps1 uses gcc -m32 and checks that both the EXE and bundled jtool.dll are
x86 PE files. It uses this directory's jtool.h and jtool.dll. It does not replace
the SDK with a copy from another tool. The GUI loads only its adjacent DLL.
The GNU C99 dialect exposes MinGW's Windows CRT handle/FILE declarations.

selftest uses mock SDK/serial functions, including hidden standard Windows
controls for the Send handler. It does not run the GUI startup, load jtool.dll,
scan USB, open a serial port, or access hardware. Run it from this tool directory
to keep its generated reports\selftest_report.md here. Its focusedtests.c suite
covers every manual input length, report/SPI2 guards with zero I/O, CMD_09
independence, idle telemetry, fragmented UART replies, firmware errors, partial
writes, DTPRINT mismatches, queue decoding across chunks, cancellation, UART
exclusion, and the 2009 UTC epoch boundaries.
Raw-log regressions use temporary files and two selftest child processes sharing
one filename to verify collision handling and preservation of earlier attempts.
They inject partial writes, flush/close errors, and creation denial, checking
sticky failure, rejected RX success, incomplete results, and zero device I/O
with released UART ownership when report, queue or SPI2 monitor cannot create
its raw log. ROOT tests cover rejected production/raw/malformed/stale/duplicate
roles, role changes during capture, full mode-0 transfers, 64 KiB pattern data,
bad checksums/sequences/payloads/truncated records, stop and close handling.

Run

  .\tools\combined_spi_gui_tester\combined_spi_gui_tester.exe

The two-pane Win32 layout is retained. Help describes profiles and read limits.
Select distinct JTOOL adapters wired to SPI1 and SPI2 for the dual-slave test.
SN entries are preferred; Manual ID entries remain a fallback. Device lists
refresh periodically and on Windows device changes while idle. Profile and
adapter selection stay locked during I/O and until a stopping SPI1 worker exits.

The UART COM dropdown enumerates Windows serial port names and remains editable.
It defaults to editable COM6. Refresh preserves the user's
typed/selected port, including an absent port; it does not change the baud field.
The baud textbox and fallback default are both 115200. The UART handle is opened
exclusively; close other serial terminals before using it.
Board testing on 2026-10-20 confirmed COM6 (CH340) reaches the MCU LIN UART:
AT+VER, AT+STATE, and the complete AT+FPGATM response succeeded at 115200 8N1.
Earlier COM47 and COM55 observations are historical. USB port numbers do not
select an MCU peripheral. A fresh ROOT role response is still required before
SPI2 capture.
Edit the COM field if USB enumeration changes; baud remains 115200.

Final hardware check after USB reconnection (2026-10-16): ROOT test r2, APP CRC
54046823, passed LIN, SPI1 telemetry and complete SPI2 wire capture: 133 frames,
128 records and 65536 verified payload bytes. Independent checks confirm every
checksum, sequence and payload byte. The earlier JSPISetVio(33) SDK=16 timeout
was resolved by reconnection. This run exposed and fixed the capture deadline
and pending=0 completion issues described below. Evidence and the restored
board state are in reports/four_modes_lin_20261015/replug_followup.md.

The hardware automation's -PreflightOnly switch checks interfaces without
sending CMD_09 or clearing/filling/consuming the stopped data queue:

  powershell -ExecutionPolicy Bypass -File .\reports\four_modes_lin_20261015\test_root_gui.ps1 -Port COM6 -PreflightOnly

ROOT test integration and SPI2 monitor

The root TEST firmware build must include BOTH switches:

  -FpgaSelfTest -DataTransferSpi2SlaveTest

Root production keeps SPI2 master. Both builds use LIN UART. The GUI requires
this exact complete line in the fresh AT+FPGATM response, followed by valid DT
pending/active status and a complete OK line:

  ROOT_IO spi1=SLAVE spi2=SLAVE uart=LIN_UART baud=115200

The production line with spi2=MASTER, a missing line (including test_spi raw),
wrong UART/baud, contradictory/duplicate role lines, firmware ERROR, or failed
UART exchange blocks SPI2. Old RX data is purged before each query. No boot
banner is cached as authorization. SPI2 requires the UART baud setting 115200.

Start SPI2 Monitor reserves UART and creates a unique spi2_wire_raw log beside
the EXE. It opens the adapter only after role validation, waits for active DT,
and reads one complete 512-byte transaction per CS assertion in standard mode 0
(JTOOL LOW_2EDG, numeric value 1). It leaves at least 100 ms between frames for
MCU DMA completion/rearming; fresh UART queries add further spacing. Full idle
0xFF frames are retained in raw evidence and retried. Bad frames or sequence
gaps fail the capture; bytes are never fabricated or joined across CS boundaries.

The monitor checks checksums and record structure and labels decoded data SPI2
WIRE. After captured frames, it finishes when DT becomes inactive or pending
reaches zero, including continuous DT with active=1. Complete record/payload
checks still apply before PASS. It also stops on error, cancellation, or its
separate 180-second capture deadline. UART queue reads retain their 60-second
budget. The longer SPI2 budget accommodates 133 DTFILL64K frames plus fresh LIN
proof and SDK serialization; external automation must allow that budget too.
The focused selftest simulates a complete 95.76-second transfer and an incomplete
capture stopped at 180 seconds. The monitor does not start/stop DT, reset the
MCU, clear pending data, or fill a queue. SPI1 telemetry and explicit commands
remain usable. A stopped/aborted GUI capture can leave MCU DT active; explicitly
send CMD_09 Params 0 before using UART queue read or preparing another dataset.

For the deterministic payload test, performed by the integrator on hardware:

  1. Load ROOT test with both build switches and connect two distinct adapters
     to the two slave buses, plus LIN UART on the same board.
  2. Prepare an empty/disposable queue explicitly. AT+DTCLEAR discards pending
     data; use it only when that is intended. Send AT+DTFILL64K and require
     DTFILL64K OK bytes=65536 records=128, then close the serial terminal.
   3. Select ROOT test, validated LIN port (default COM6) / 115200, both adapters,
     and Verify DTFILL64K payload.
     Start SPI2 Monitor, then explicitly send CMD_09 with Params 1 over SPI1.
  4. Require SPI2 WIRE DTFILL64K PASS after the raw log closes successfully.
     Verification requires sequence 0 onward, every frame checksum, exactly
     128 binary type-0x7E records of 512 bytes, and all 65536 A..Z pattern bytes.
     Additional/unexpected records, mismatches and truncation fail this test.

This PASS verifies received ROOT test SPI2 bytes. It does not certify an FPGA
receiver or production end-to-end delivery. Local counters and UART queue data
cannot produce this result. UART replies and every full SPI2 RX frame, including
invalid frames, are saved with the existing checked write/flush/close handling
and atomic collision suffixes. Failure to save evidence makes the run incomplete.

SPI2 monitor, queue read and reports share exclusive UART ownership. Stop waits
for in-flight SDK/UART calls to return before releasing resources; window close
keeps processing messages until workers exit, then releases handles and locks.

GUI control IDs for parent-driven automation

  Window class: CombinedSpiGuiTesterWindow
  1026 ROOT profile combo: index 0 production (default), index 1 dual-slave test.
       After CB_SETCURSEL, notify the parent with WM_COMMAND / CBN_SELCHANGE.
  1002 SPI1 adapter combo; 1003 SPI2 adapter combo: choose distinct JTOOL SNs.
  1020 editable LIN COM combo (COM6 default); 1021 baud edit (115200).
  1028 Verify DTFILL64K checkbox: BM_SETCHECK / BST_CHECKED enables verification.
  1009 Start SPI2 Monitor / Stop SPI2 Monitor button (BM_CLICK).
  1007 Start SPI1 TM / Stop SPI1 TM; 1010 Start/Stop TM RX.
  1011 SPI1 command combo: index 8 selects CMD_09.
  1012 Params edit: "1" starts DT, "0" stops it; 1013 Send button.
  1027 Read DT Queue (UART) / Cancel Queue Read button.
  1022 Run Report Tests; 1023 legacy long-run button (disabled/SKIP).
  1015 SPI1 log; 1016 SPI2 wire/queue log; 1019 status text.

The normal GUI is the hardware entry point; selftest remains strictly offline.
The parent must validate firmware/port/wiring before driving these controls.

SPI1 commands and telemetry

Start SPI1 TM opens one adapter handle. Each request makes exactly ONE
122-byte SPIWriteRead call: MOSI carries a 10-byte command/poll plus 112 zeros;
MISO simultaneously carries the full preloaded telemetry snapshot, from byte 0.
No extra zero transactions, 20/50-ms response gaps or 2-second read loop remain.
The MCU preloads its first snapshot at initialization. After a completed
transaction it processes the received command, preloads the next snapshot, and
rearms the one-shot transfer group. An armed snapshot is immutable, even while
waiting for clocks. The same transaction cannot report its own command effects.
After a long idle, the first frame still contains the previously loaded snapshot.

With TM RX on, the first idle poll starts after 1000 ms; later polls start
1000 ms after the previous request START. Commands reset that timer. An idle
poll is 76 25 00 00 00 00 00 00 00 00 plus 112 zeros. It has no RC queue,
counter/log or Flash side effects; physical RX is counted. Zero/FF input also
shifts out preloaded telemetry but does not execute a command.
Report telemetry reads use the same single-call contract. Bad checksum/header
or SDK failure ends that transaction with an error; there are no dummy reads or
automatic command replays. Automatic polling resumes after another second.

There is one pending-command slot, checked every 5 ms by the worker. TM RX off
disables idle polls; manual commands still perform one full-duplex transaction.
With the monitor off, Send opens the adapter, exchanges one frame, then closes.
Different transactions must allow command processing and MCU rearm time; no
READY line or measured minimum inter-transaction interval is provided. This
does not support permanent CS-low, gapless multi-frame streaming. Rapid command
submissions and real adapter clock continuity still need hardware validation.
CMD_09 does not suspend SPI1 telemetry or automatically start a USB capture;
SPI2 operates independently. Params 1 starts DT and Params 0 stops DT.

Every normal or manual SPI1 command transfers one 122-byte transaction. The normal
builder puts its 10-byte command at the beginning and zero-fills the remainder.
Manual raw SPI1 frame accepts 1..122 hex bytes and zero-pads to 122 bytes without
altering any supplied byte or checksum. Empty input and more than 122 bytes are
rejected. Manual report sends follow the same transfer contract.

  Manual short contents: 76 25 09
  Manual CMD_09:          76 25 09 01 00 00 00 00 00 0A
  Manual long contents:  76 25 09 01 00 00 00 00 00 0A AA BB

All three examples generate 122 wire bytes. Short/long negative report cases
describe malformed transfer contents, not physically short/long SPI transfers.

Telemetry is DATA0..121 in one continuous CS-low transfer, without tail padding.
The MCU uses 61 MSB-first 16-bit words (high byte first); the host sends 976
clocks before releasing CS. There is no 20-ms wait inside those 122 bytes.
The very first transaction must contain valid preloaded telemetry. The reader
checks EB 90 and B121=sum(B2..B120) modulo 256 in the same transaction as the
command/poll. ADC is B44..B53; only ACM channels 4..8 remain at B72..B111;
reset/load/faults are B112..B120. Each valid response is logged; visible text is
bounded. Daily logs use logs\spi1_YYYYMMDD.log and
logs\spi2_YYYYMMDD.log under the working directory.

Command examples (Params field)

  CMD_01 workMode 0..7:   3
  CMD_02 rate 0..2:       2
  CMD_05 frequency Hz:    473200000
  CMD_09 DT switch:       0 or 1
  CMD_0A register write:  0xC020 0xAABBCCDD
  CMD_07 reset flags:     1 0 (ARM logs only)
  CMD_0B register read:   0x0001 0xC020 (device, address; device is echoed)
  CMD_0C rollback:        1 0 (ARM logs only)
  CMD_0D DC parameters:   0x81 0x0010 0xFFF0 (channels 0 and 7)
  CMD_CC satellite time:  54298897 500 (seconds, milliseconds); now; or
                          03 3C 89 11 01 F4 (six raw hex bytes)

CMD_CC broadcasts four big-endian seconds and two big-endian milliseconds
(0..999), epoch UTC 2024-11-29 00:00:00. The ARM converts to the existing
2009-01-01 epoch for four-byte DT record timestamps (+502070400 seconds).
The long-run test converts the PC clock and verifies record seconds. Values
that would overflow the existing uint32 record timestamp are rejected.
CMD_0E is obsolete. Do not send the former CMD_0D UTC frame.

Read DT Queue (UART)

Click Read DT Queue (UART) in the SPI2 area. The button changes to Cancel Queue
Read while a background reader owns UART. SPI1 telemetry may continue. Manual
commands are blocked during the queue read to prevent this GUI starting DT or
changing the queue underneath it. Reports, queue reads and the SPI2 monitor
exclude each other from UART; a report also owns SPI1 until stopped/completed.

The reader sends AT+FPGATM and requires the DT line's active=0. If active=1,
it ends the read and displays instructions to send CMD_09 with Params 0 and
retry. It never sends a stop, DTCLEAR, DTWRITE, or flash command itself.

While stopped, it uses only explicit bounded requests:

  AT+DTPRINT=0,512
  AT+DTPRINT=512,512
  ...

The actual firmware response grammar is:

  DT len=<total> offset=<requested offset> count=<returned byte count>
  <space-separated two-digit hex bytes, omitted for an empty queue>
  OK

Each count must equal min(512, total-offset); the last chunk can be shorter.
The reader validates total, offset, count and the exact number/format of bytes.
FPGATM is rechecked before each chunk and after the final chunk. A changed total,
active transfer, malformed reply, UART error, trailing partial record, or cancel
ends the read. Reads are limited to 1 MiB, a 60-second budget checked between
chunks, and a 3-second timeout per UART response. In-flight UART commands remain
bounded. Appends by another producer can invalidate a read; retry on a stopped,
stable queue. The firmware does not provide an atomic snapshot identifier.

Record bytes are decoded incrementally across chunks using the existing
8-byte record header (2009 time, format, type, big-endian payload length).
The log labels these records UART QUEUE and identifies source chunks. Raw
commands and received bytes, including partial/error responses, are written to
reports\uart_queue_raw_YYYYMMDD_HHMMSS.log next to the EXE. Names are reserved
atomically with create-new semantics; collisions use _1, _2, etc. before .log,
including simultaneous attempts in separate processes. Existing logs are never
truncated. A raw log must be created before the reader opens UART. Displayed
payload previews can be shorter than the complete raw response.

Raw writes, flushes and final close are checked. A failure stops the read and
marks the saved evidence incomplete; the file may contain only a prefix of the
attempt. Queue completion is displayed only after successful finalization.

UART QUEUE verifies queued record structure only. It cannot prove SPI2 clocks,
CS boundaries, frame checksum, FPGA reception or end-to-end delivery. An empty
queue or MCU-local sent counter is not wire evidence. Offline SPI2 frame/parser
selftests remain available; the sync parser never invents a missing initial 1A.

Report tests and long run

Run Report Tests generates reports\report_YYYYMMDD_HHMMSS.md and a raw UART
response/result log alongside the EXE. Stop Report Tests requests cancellation.
UART replies are assembled across reads, success requires complete expected
lines, and firmware ERROR replies cannot pass on an embedded substring OK.
Markdown details escape nonprintable UART bytes and table delimiters; the raw
log retains the original received bytes for diagnosis.
Report raw logs use the same exclusive creation and collision suffixes as queue
logs. Creation failure aborts before hardware checks. UART/result writes and
final flush/close failures make the run incomplete, and the Markdown report
explicitly marks the raw evidence FAILED. The partial raw file is retained.

Supported SPI1/UART rows retain their command, telemetry and RC-log checks,
including workMode/rate traversals and malformed page cases.
CMD_0A write-register is retained by the confirmed project requirement,
overriding the reserved label in protocol v0.8. Automated TC-10, TC-11 and
FL-08 remain SKIP: register write/readback needs a connected 8710, production
firmware and a suitable writable register whose original value can be restored.
The report does not send CMD_0A automatically; manual CMD_0A remains available.
Legacy report rows requiring SPI2 wire evidence remain SKIP in BOTH profiles
with the explicit DMA-scenario-not-implemented reason:

  TC-09, TC-13, DT-01..DT-04, ER-05, ER-07,
  FL-01, FL-05, FL-06, FL-07, FL-12.

Those rows skip before their test mutations, including UTC changes, queue
clearing and CMD_09 start. The ER-07/FL-12 Loop button is disabled; its handler and
worker also return SKIP before any I/O. Historical/local iteration counters
cannot produce PASS. Queue reads never add PASS to wire or end-to-end rows.
External RF, reset, upgrade and other manual-only requirements retain explicit
SKIP reasons. The separate ROOT test monitor/DTFILL64K verification provides
wire checks without promoting these incomplete report scenarios to PASS.
TC-12 rollback is manual-only because it writes the boot flag and resets the
board; verify and clear that flag as part of a dedicated rollback test.

ADC channel mapping (2026-11-25 protocol section 1.3)
---------------------------------------------------
The document names inputs ADC0..ADC4; the board names them ADC1..ADC5.
B44..B45: ADC1 / AD1IN0 / W14, ARM temperature, signed degrees C.
B46..B47: ADC2 / AD1IN1 / V17, PA temperature, signed degrees C.
B48..B49: ADC3 / AD1IN2 / V18, RF 3.3 V, unsigned mV.
B50..B51: ADC4 / AD1IN3 / T17, RF 1.2 V, unsigned mV.
B52..B53: ADC5 / AD1IN4 / U18, PA voltage, unsigned mV.
All five values are big-endian 16-bit. Voltage inputs use 1/2 dividers.
RX status is B54..B61, with B59..B61 reserved zero.
Firmware UART prints only DT TX seq=<wire packet number> for each completed
SPI2 data frame. It does not enqueue these diagnostics as new data records.
