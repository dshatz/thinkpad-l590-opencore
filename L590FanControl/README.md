# ThinkPad L590 (i5-8265U) fan + CPU limit fixes for macOS (OpenCore)

## Problems
1. **EC doesn't run the fan automatically under macOS.**
2. **CPU throttles at 70 C**: firmware sets TCC offset 30 in MSR `0x1A2` (TjMax 100 - 30).
3. **CPU capped at ~15 W sustained**: MSR PL1 (`0x610`) says 25 W, but the MMIO copy
   (MCHBAR + `0x59A0`) is lower, and the CPU obeys the lower one. `SSDT-PLMMIO-L590`
   raises the MMIO copy to 44 W at boot, so the MSR value (set with `voltageshift power`)
   is the effective limit. Verified 2026-11-16: 8-thread load holds ~3.0 GHz / ~25 W /
   85-90 C with fan at level 7 (was 2.5 GHz / 15 W / 65-70 C).

## Pieces

| Where | What |
|---|---|
| `EFI/OC/ACPI/SSDT-ECRW-L590.aml` (source: `SSDT-ECRW-L590.dsl`) | EC byte read/write methods so YogaSMC can access EC RAM |
| `EFI/OC/ACPI/SSDT-PLMMIO-L590.aml` (source: `SSDT-PLMMIO-L590.dsl`) | Sets MMIO PL1/PL2 to 44 W at boot (skips if locked) |
| `EFI/OC/Kexts/YogaSMC.kext` | Userspace access to the EC (used by `l590fan`) |
| `EFI/OC/Kexts/VoltageShift.kext` | MSR access driver (VoltageShift 1.25, x86_64 slice only). Injected by OpenCore, so SIP stays on |
| `l590fan.c` / `com.local.l590fan.plist` | Fan daemon: reads CPU temp at EC `0x78`, writes fan level (0-7) to EC `0x2F` |
| `voltageshift` / `com.local.cpulimits.plist` | Daemon that writes MSR `0x1A2 = 0x640000` (TCC offset 0, throttle at 100 C) at boot + hourly |

`config.plist` has entries for the SSDT and both kexts. Backups:
`config.plist.bak-before-fan`, `config.plist.bak-before-voltageshift`, `config.plist.bak-before-plmmio`.

Rebuild an SSDT: `iasl SSDT-xxx.dsl` (from `brew install acpica`), copy the `.aml` to `EFI/OC/ACPI/`.

## Install (on the Mac, in Terminal; `sudo` needs a real terminal)

```sh
sudo sh install.sh             # builds + installs l590fan, starts at boot
sudo sh install-cpulimits.sh   # installs voltageshift + 100 C throttle daemon
```

Uninstall both: `sudo sh uninstall.sh`

## Fan daemon (`l590fan`)

- Curve (C, up / down): L1 45/40, L2 50/45, L3 55/50, L4 60/55, L5 65/60, L7 70/64 (level 6 skipped).
- Temperature smoothed (~4 s); steps up immediately, steps down one level per 20 s.
- Only writes EC `0x2F` when it differs (rewriting every cycle made the fan pulse).
- On exit: level 7. `sudo l590fan -a` hands the fan back to EC auto (`0x80`). That mode is broken on this machine, so stop the daemon first and watch temps.
- `sudo l590fan -v` for live output (stop the daemon first). Log: `/var/log/l590fan.log`.
- YogaSMC allows one client: don't run YogaSMCNC.app at the same time.
- HWMonitorSMC2's "fan control" does nothing here (writes SMC keys, not the EC). Use it for monitoring only.

## Checking CPU state

```sh
voltageshift info     # freq, package power, temp, PL1/PL2 (works without sudo)
voltageshift mon      # continuous
voltageshift read 1A2 # TCC offset in bits 29:24 (should be 0)
voltageshift read 64F # current perf-limit reasons (bit 10 = PL1, bit 1 = thermal)
```

Undervolting is blocked on this BIOS ("OC mailbox cmd failed").
