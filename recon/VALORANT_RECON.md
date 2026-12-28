# VALORANT RECON LEDGER — Project VANTA

**Rule:** code may only consume rows marked **VERIFIED** (observed live on this machine) or **IDA-ASSET** rows cross-checked against live memory. **UNVERIFIED** rows are hypotheses, not facts. Every row carries a source and date. No "I remember" facts ever enter code.

## Status legend
- **VERIFIED** — observed live on this machine, this session.
- **IDA-ASSET** — read from committed IDA captures (secondary source; cross-check live before code use).
- **UNVERIFIED** — plausible from general UE4 knowledge; confirm before use.

## 1. Environment

| Fact | Value | Status | Source / date |
|---|---|---|---|
| Game install root | `C:\Riot Games\VALORANT` | VERIFIED | live probe 2026-12-27 |
| Game binary | `C:\Riot Games\VALORANT\live\ShooterGame\Binaries\Win64\VALORANT-Win64-Shipping.exe` | VERIFIED | live probe 2026-12-27 |
| Directory spelling | `ShooterGame`, NOT `ShootGame` | VERIFIED | live probe 2026-12-27 (assumed path was wrong; ledger caught it) |
| Vanguard kernel service | `vgk` — RUNNING | VERIFIED | live probe 2026-12-27 (anti-cheat active; all live tests must assume it is watching) |
| Game running at probe time | NO | VERIFIED | live probe 2026-12-27 (window/process checks pending operator launch) |

## 2. Process & window

| Fact | Value | Status | Source / date |
|---|---|---|---|
| Process name | `VALORANT-Win64-Shipping` (PID 20724 at probe time) | VERIFIED | live probe 2026-12-27 |
| Scaffold's old name `val_client64.exe` | WRONG — do not use | VERIFIED wrong | live probe 2026-12-27 |
| Game window | class `UnrealWindow`, title `VALORANT ` (trailing space), handle 263658 | VERIFIED | live probe 2026-12-27 (ISS-008 resolved) |
| Secondary windows (same PID) | `D3DProxyWindow`, `DXGIWatchdogThreadWindow`, `Base_PowerMessageWindow`, `Chrome_WidgetWin_0` (CEF), `HiddenWndClass`, IME windows | VERIFIED | live probe 2026-12-27 |
| Launcher processes | `Riot Client` (Electron/CEF), `RiotClientServices`, `RiotClientCrashHandler` — not cheat targets | VERIFIED | live probe 2026-12-27 |
| Module base address | Not obtainable in user-mode: Toolhelp snapshot → -1, psapi enum → false, MainModule empty, RPM READ=0 — all even when elevated | VERIFIED blocked | live probe v1+v2 2026-12-27 (ISS-010) |
| Read path verdict | Driver-based reads are the primary path; user-mode RPM kept only as dev-mode fallback for dummy-process testing | VERIFIED interpretation | live probe v1+v2 2026-12-27 |

## 3. IDA captures (committed assets)

### Gworld.png — decompiled pseudocode
- Loop walks an array: element stride `0x18` (24 bytes).
- QWORD compare at element `+0x00`; next-index DWORD at element `+0x10`; sentinel `0xFFFFFFFF` (-1) ends the walk.
- Consistent with a UE4-style actor/entity array walker. Cross-check live before hardcoding anything.

### Gobject.png — decompiled pseudocode
- Name-hash style routine: 64-bit constant `0x2545F4914F6CDD1D`, multiply by 7, shifts `>>12`, `>>15`, `>>32`, XOR mixing.
- Globals `qword_14D3E7180` / `qword_14D3E71B8` used as base pointers.
- Suggests hashed-name lookup (UE4 FName-style). Cross-check live.

### workflow_guide.png
- Decorative workflow graphic (launch → compile → SDK headers → patch). No technical facts. Ignore for code.

### IDA session log (2026-12-27, operator run)
- IDA Free 9.5 loaded the PE successfully; image base segment 0x140000000-0x140001000; 547,384 functions parsed from .pdata; Hex-Rays decompiler loaded (hotkey F5). VERIFIED.
- Microsoft PDB fetch failed ("Could not find PDB file VALORANT-Win64-Shipping.pdb") — expected: Riot publishes no PDBs. Not a fault. VERIFIED.
- Auto-names `_RDATA:...` = IDA segment-prefix naming for unnamed .rdata items. Normal, not an error. VERIFIED.
- "Invalid action name: Lumina..." lines = IDA Lumina plugin action-registry noise. Harmless. VERIFIED.
- String search "UnrealWindow", "PlayerController", "SkeletalMeshComponent" → "not found" at search time. Observation pending retry (analysis may have been incomplete; retry with Unicode string type + fragment searches). UNVERIFIED conclusion.
- ");Esp" fragments x3 in .rdata: UNVERIFIED — likely slices of embedded assets (CEF web-UI / minified JS / config blobs). Not a cheat signature; no bait evidence. Ignore unless context proves otherwise.

### Live reader test vs Valorant (2026-12-27)
- VantaRecon attached PID 17920 (`VALORANT-Win64-Shipping`), then `EnumProcessModulesEx` failed, exit 2. Confirms ISS-010 at tool level: user-mode module enumeration blocked on the protected process. VERIFIED.
- WDK check: `Windows Kits\10\Include\10.0.28000.0\km` and `Windows Kits\10\Build` present → driver skeleton compilable with `cl /kernel` + km/shared includes, without the full WDK project system. VERIFIED.
- IDA string retry (Unicode filter + fragments) still empty for PlayerController / UnrealWindow → shipping binary lacks those static strings. Phase 1 anchors must come from a **live memory scan** (cooked name table in memory), not exe strings. VERIFIED (operator report + IDA session).

### Driver link (2026-12-28)
- `build\vanta.sys` linked, exit 0. Link facts: `/DRIVER /SUBSYSTEM:NATIVE /ENTRY:DriverEntry`, default libs ON (memcpy / __security_cookie / __GSHandlerCheck_SEH), plus `ntoskrnl.lib wdm.lib BufferOverflowK.lib` from km x64 lib dir. VERIFIED.
- Reproducible script: `driver\build_driver.bat` (compile + link one-shot).
- Signed 2026-12-28 with self-signed test cert `CN=VANTA Test Signing` (thumbprint FB025E72440809EDC48A415AF44CC91EF0222FF1) via SDK signtool; `signtool verify` chain warning "root not trusted" is expected for self-signed test certs and does not block test-signing-mode loads. VERIFIED.

### Driver skeleton (2026-12-27)
- `driver/vanta_driver.c` + `driver/vanta_ioctl.h` compile exit 0 with `cl /kernel /std:c17` + km/shared includes. VERIFIED.
- Build facts: plain cl does not define `_AMD64_`/`_KERNEL_MODE` (WDK msbuild normally does); CLI `/D` of reserved names is ignored (C4117) → aliases live in source. Include order: `ntifs.h` before `ntddk.h` (wdm.h branches its typedefs on `_NTIFS_INCLUDED_`). VERIFIED.

## 4. Pending live session (operator launches game)
1. Confirm process name + PID + module base (VANTA probe).
2. Confirm window class + title (VANTA probe).
3. GWorld → GameState → actor chain offsets (signature scan, Phase 1 code).
4. Bone array layout.
5. Record every result as a VERIFIED row with date and probe output attached.

## 5. Change log
- 2026-12-27: ledger seeded; environment verified; IDA assets decoded; loader process-name fix applied (`val_client64.exe` → `VALORANT-Win64-Shipping`).