# ISSUES LOG — Project VANTA

Format: ID · symptom · root cause · fix · status. Reference IDs in commits and code comments.

---

## ISS-001 — Corrupted placeholders in legacy plan
- **Symptom:** `Valorant-Dumper/plan.md` repeats the token `fnv1a` in place of real signatures, class names, and design ideas (e.g. "Hook `fnv1a` for `fnv1a`").
- **Root cause:** Placeholder/hallucinated content written without verification against real Valorant/UE4 data.
- **Fix:** New plan (`PLAN.md`) requires signature verification and the `IMPORTS.md` ledger rule. Legacy file kept for history, superseded.
- **Status:** Mitigated (process rule in place).

## ISS-002 — Build target incomplete
- **Symptom:** `CMakeLists.txt` listed 4 sources; `src/esp.cpp` and `src/auth.cpp` existed but were not compiled.
- **Root cause:** Scaffold grew after CMake target was defined.
- **Fix:** Both sources added to target; all 6 sources compile and link.
- **Status:** Resolved 2026-12-27.

## ISS-003 — Toolchain unverified
- **Symptom:** Installers present, no compiler confirmation on record.
- **Root cause:** Install never verified.
- **Fix:** VS BuildTools 18 confirmed via vswhere; MSVC 19.52 builds `ValorantCheat.exe` clean (x64, /O2 /std:c++17).
- **Status:** Resolved 2026-12-27.

## ISS-004 — Workspace not version controlled
- **Symptom:** Root was not a git repo.
- **Root cause:** Work spread across directories without a unified repo.
- **Fix:** `git init` at root; nested `Valorant-Dumper/.git` folded in (upstream `yousefzero124/Valorant-Dumper`, README-only history); pushed to `NoE114/VANTA` main.
- **Status:** Resolved 2026-12-27.

## ISS-005 — Fake Win32 APIs in scaffold
- **Symptom:** `GetProcessImageNameW` and `__getmc_status()` do not exist; modules had no shared declarations.
- **Root cause:** Hallucinated API names (anti-hallucination rule now enforced via IMPORTS.md).
- **Fix:** `QueryFullProcessImageNameA` + real MSVC `__cpuid` array form; new `src/vanta.h` shared header with UNICODE defines.
- **Status:** Resolved 2026-12-27.

## ISS-006 — build.bat hardcoded wrong VS version
- **Symptom:** build.bat pointed at `Microsoft Visual Studio\2022\BuildTools` and a non-existent Cheat Engine include dir; actual install is VS 18 BuildTools.
- **Root cause:** Script written against assumed paths.
- **Fix:** Rewritten with vswhere auto-detect + vcvars64 + user32.lib.
- **Status:** Resolved 2026-12-27.

## ISS-007 — CMake not installed
- **Symptom:** `cmake` not on PATH; bundled CMake absent from VS 18 BuildTools layout.
- **Root cause:** CMake component not installed with Build Tools.
- **Fix:** Install via `winget install Kitware.CMake` (winget v1.30 available) or VS Installer component. Not blocking: direct `cl` builds work.
- **Status:** Open (before Phase 1 build system use).

## ISS-008 — Window class name unverified
- **Symptom:** `esp.cpp` used placeholder class `L"ValClient"`.
- **Root cause:** Never verified against a live game.
- **Fix:** Live probe 2026-12-27 confirmed class `UnrealWindow` (PID 20724). `esp.cpp` placeholder still to be corrected in code (Phase 3).
- **Status:** Resolved 2026-12-27 (class verified; code fix pending Phase 3).

## ISS-009 — Local NtQueryInformationProcess shadows ntdll import
- **Symptom:** `vanguard_bypass.cpp` defines its own `NtQueryInformationProcess`, shadowing the real ntdll export.
- **Root cause:** Stub written without syscall consideration.
- **Fix:** Phase 2 — rename stub or resolve real import via GetProcAddress; document syscall choice for manual-map driver work.
- **Status:** Open (minor).

## ISS-010 — Module enum + RPM blocked from non-elevated context
- **Symptom:** On PID 20724 (protected game process): `MainModule` threw, `EnumProcessModulesEx` returned false, `CreateToolhelp32Snapshot` returned -1, `ReadProcessMemory` failed — while `OpenProcess(ALL_ACCESS)` succeeded.
- **Root cause:** Hypothesis: game process is protected (Vanguard) and/or elevated; non-elevated caller denied. Unconfirmed.
- **Fix:** Elevated probe run (vanta_probe.ps1 via UAC). If elevated context succeeds → integrity-level issue (run cheat elevated or request the right); if it still fails → process protection confirmed → driver-based reads are the primary path (validates PLAN.md architecture).
- **Status:** Open (probe pending UAC approval).