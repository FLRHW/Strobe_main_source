# Main firmware independent build and Git hygiene

The main CubeIDE project remains the authoritative local project. Independent build uses scripts/firmware_sources.txt and scripts/check_firmware_build.py, pinned ARM GCC 14.3.1 in GitHub CI (archive checksum verified). Default -O0/no LTO matches inherited Debug generated makefile; Release -Os unchanged. Includes all original defined clock/platform symbols (20 MHz HSE). Native tests -Og with ASan/UBSan. No firmware artifacts uploaded. Linker memory regions 64 KiB FLASH/32 KiB SRAM; no main calibration flash reserve.

Local independent build with installed toolchain:
```sh
python3 scripts/check_firmware_build.py --out /tmp/strobe-main-build
```
Output directory must be empty and outside repository. --toolchain-dir /path/to/bin if not on PATH, --opt O0/Og/O1/O2/Os optional. JSON report, ELF/map/log remain local. Add new application C/ASM sources to manifest; checker rejects missing/duplicate entries. Static RAM includes linker reservations, not measured runtime high-water stack. Main timing-sensitive loop count measurements require hardware regression for optimisation or code changes.

Debug/ and Release/ ignored; 92 inherited generated Debug files removed from current tree without rewriting history. Inspect git status/diff before pulling; preserve any needed local artifacts outside repository. If tracked generated outputs block pull, restore only generated Debug files after reviewing changes; do not discard source edits. Refresh project, clean/build, verify git status. See SESSION_STATE for exact CI runs and paired draft status. Never flash one new protocol board into an operating legacy pair; isolated/discharged HV verified safe, independent physical inhibit. No live firmware programming performed by CI.
