# Phase 1 Test Tools

The five Phase 1 C tests run on a Windows host. Build and run
them with `powershell -ExecutionPolicy Bypass -File tools/run_phase1_host_tests.ps1`.
The runner needs GCC in `PATH` and writes binaries under the ignored `tmp` folder.

The `test_phase1_*.ps1` programs exercise a connected target board. Build the CAN
tool with `tools/gui_tester/build.ps1` first. Run board tests one at a time. The
default AT port is COM47, the default RS422 port is COM41, and both use 921600 baud.
Pass `-Port`, `-ControlPort`, `-Rs422Port`, or `-Baud` as supported by each script
when Windows assigns different ports. Pass `-ExpectedVersion` to tests that accept
it when a specific image version must be enforced.

| Scripts | Scope |
| --- | --- |
| `test_phase1_at_acm.ps1`, `test_phase1_at_modes.ps1`, `test_phase1_at_txdc.ps1` | ACM request/status, mode entry/stop, TX DC live register and reboot checks |
| `test_phase1_dt08_pause.ps1` | RS422 receiver pause and new-frame recovery |
| `test_phase1_registers.ps1` | AT register write/read, CAN readback, reserved CAN 0x0A rejection |
| `test_phase1_tc13_reserved_utc.ps1` | Reserved CAN 0x0D rejection and UTC independence |
| `test_phase1_tc33_modes.ps1`, `test_phase1_tc33_negative.ps1` | CAN mode 0..7 and invalid-frame behavior |
| `test_phase1_upgrade_prepare_timeout.ps1` | Upgrade prepare timeout and immediate retry |
| `test_phase1_utc_burst.ps1`, `test_phase1_utc_edges.ps1` | UTC broadcast burst and boundary behavior |

`phase1_at_commands.ps1` is a shared AT serial helper for the two TC33 scripts.
The board tests can change stored work mode, TX DC settings, register contents,
UTC, upgrade state, or the RAM data-transfer queue. Their cleanup paths restore
known settings where possible. Run them only on a test board with its current
configuration recorded; the TC33 negative test requires the documented baseline
parameters. TX DC tests restore effective values but can update the stored valid
mask. The UTC tests deliberately replace the software time base.

Raw execution logs belong in a separate test evidence archive. `docs/evidence/`
is ignored by Git, so committing these tools does not commit board observations.

## Parameter V4 and connected-interface regression

The current bench uses AT COM47 and RS422 COM43 at 921600 baud. When both JTool
devices are present, set `MIAOYUE_CAN_SERIAL` to the CAN A adapter serial number
before running `gui_tester.exe` based tests. The bench value is `206B358B3543`;
CAN B uses `2075357E3543`. A requested adapter that cannot be opened is an error.

| Tool | Purpose |
| --- | --- |
| `run_param_store_tests.ps1` | Host CRC, semantic checks, dual replica commits, migration, simulated write interruption, ownership and bounds |
| `test_param_store_board.ps1 -ExpectedVersion 1.0.18` | Same-value save 100 times, eight rates, 14 fields and eight DC pairs across reset, payload magic collision, 130 updates through sector reclamation; restores the starting values |
| `test_phase1_followup_board.ps1` | CAN DC configuration, upgrade mutation guards and exit, long input recovery, partial command across reset; restores DC |
| `test_can_ports_board.c` | Select adapter by serial; CAN A/B acknowledgment, telemetry, recovery, silence, orbit/attitude broadcasts |
| `test_external_cache_board.c` | Fill 332800 bytes, reset, verify 327680 persisted bytes in RS422 frames; explicitly observes loss of the 5120-byte RAM tail |
| `test_external_capacity_board.ps1` | Fill the 64 MiB device to the pending-data limit, test rejection without overwrite, sample boundaries, reset and reuse; clears the test queue |
| `test_external_service_board.ps1` | Twenty external Flash fills with concurrent CAN A rate changes; requires exactly one acknowledgment and execution per command, checks cache length and parameter replicas, restores rate 6 and clears the queue |
| `test_config_concurrency_board.c` | AT-21: twenty pairs of AT full-parameter and CAN frequency submissions, alternating host order without a wait; checks all 14 fields after each reset and restores the starting settings |
| `read_board_state.js` | TI DSS read-only Bank7/CAN snapshot using the matching application map |
| `check_param_snapshot.py <bank7.bin> --confirmed-slot 2` | Independent Python zlib CRC check, byte-for-byte replica comparison, and confirmed boot slot/report check; use `--trial-slot 1` for an unconfirmed AppA trial instead |

Build either C board tool with GCC, for example:

```powershell
gcc -std=c99 -Wall -Wextra -O2 tools/test_can_ports_board.c -o tmp/test_can_ports_board.exe -lcomctl32 -lcomdlg32 -lwinmm -lgdi32
```

Place the existing `jtool.dll` beside the executable. CAN tool arguments are
`<adapter serial> <A|B> <smoke|broadcast|silence|poll|rate> [seconds|rounds|rate]`;
external-cache tool arguments are `<AT port> <RS422 port>`; configuration-concurrency
tool arguments are `<AT port>` with `MIAOYUE_CAN_SERIAL` selecting CAN A. Hardware tests must
run one at a time, with one deliberate exception: CAN B `poll 100` may run alongside
`test_external_service_board.ps1` on CAN A to check service during Flash writes.
The service test requires the documented baseline rate 6 and control-ready state.
PC timing measures adapter-to-PC response latency; it does not establish the
protocol's 2 ms first-response timing requirement. `rate` uses a 1 second regression
threshold and checks exactly one confirmation during its 4 second capture window.
External-cache tests clear pending data; use a backed-up test board. Host fault
injection and software resets do not validate an interruption of physical power.

## AT and interface contract follow-up

- `run_phase1_host_tests.ps1` also runs `test_phase1_monitor_contracts.c` and
  `test_phase1_payload_contracts.c`: fault bits, watchdog toggling, boot record
  boundaries, and rejection of configuration changes after a backend read failure.
- `test_phase1_at_matrix.ps1 -Suite Parser` selects a suite; available suites are
  `Parser`, `States`, `Transfer`, `Acm` and `Rf`. They test the current
  command parser, mode 0–7 diagnostic guards, active data-transfer guards, ACM
  completion/results, and RF RX-gain write/read respectively. Run each suite
  separately. It requires the documented rate 6 / 504308000 Hz baseline and an
  empty queue. Cleanup clears test data, saves mode 0, stops, and resets to reload
  DC settings. `Reproduce` demonstrates the old defects and is expected to fail
  on the unfixed firmware; use the normal suites for regression.
- `Rf` is explicitly authorized for RX-gain write address `0x8C`, read `0x0C`,
  and value 126 only. It tests individual masks, zero, 0x55/0xAA/0xFF and restores
  configuration by reset. A failed readback is a test failure even if WRF returned OK.
- `test_phase1_fault_bitmap.js <ccxml> <matching AppB map> <repo>` uses TI DSS to
  write only the four-byte AppFaults RAM object, test zero/14 individual bits/all
  14 bits, and restore its original value in a finally block. It calls
  `check_phase1_fault_bitmap.ps1` to compare SELFTEST with CAN A telemetry.
  Build `tmp/parameter_v4/test_can_ports_board.exe` and place `jtool.dll` beside it.
  Run only against the exact map of the running firmware, with no other board test
  active. This tests reporting, not physical fault detection or reset policies.
- CAN tool mode `faults <expected bitmap>` validates telemetry bytes 49–52.
- Flash erase/program diagnostics now require CONTROL_READY, no active transfer
  and no pending data. Call DTCLEAR explicitly before an intended destructive test.
