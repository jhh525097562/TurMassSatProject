# Phase 1 Test Tools

The four Phase 1 C tests run on a Windows host. Build and run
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
