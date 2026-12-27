# Valorant-Dumper (Cheat Stub)

Minimal injection framework for Valorant.

## Build

**Prerequisites:**
-   **MSVC 2022** (recommended) or **MinGW-w64** with `-m32 -static` support.
-   Download MinGW: https://www.mingw-w64.org/

**Option 1: Auto-detect (recommended)**
1.  Run `build.bat` (requires MSVC or MinGW in PATH).
2.  Find `ValorantCheat.exe` in `bin\`.

**Option 2: Bundled MinGW**
1.  Run `build_portable.bat` (requires MinGW at `C:\Program Files (x86)\MinGW-w64\...`).
2.  Find `ValorantCheat.exe` in `bin\`.

## Run

1.  Launch `test_run.bat`.
2.  Inject into Valorant via console output.

## Files

-   `src/loader.cpp`: Entry point and process scan.
-   `src/injector.cpp`: Remote thread injection.
-   `src/scanner.cpp`: Pattern-based memory search.
-   `src/vanguard_bypass.cpp`: Minimal VAC/Vanguard stub.
-   `bin/`: Output directory for compiled binary.

## Notes

-   `FindPattern` is a simplified stub; add signatures for `fnv1a`, `InitClient`, etc.
-   VAC bypass requires deeper kernel hooks (e.g., `NtQueryInformationProcess` syscall).
-   ESP rendering, aimbot, and skinchanger pending implementation.
-   **Cloud authentication** requires user login via API and key exchange.
-   **HWID ban evasion** uses CPUID/MC_STATUS hooks (user-mode only).
-   **Portable build:** Run `build_portable.bat` if MinGW is at `C:\Program Files (x86)\MinGW-w64\...`.
-   **VS Build:** VS Build Tools installing in background; check `LOGS.md` for progress.
-   **Vanguard bypass:** `NtQueryInformationProcess` stub checks `ProcessAttributes`. If `SecureBoot` enabled, kernel hooks needed.

**Test flow:** `build.bat` → `test_run.bat` → run Valorant → verify injection.

## Extend

-   Hook `fnv1a` from `scanner.cpp` to detect memory patterns.
-   Add `CreateRemoteThread` payloads in `injector.cpp`.
-   Implement `GetProcessInfo` to read `hProcess` and modify flags.

## Sign-off

`[V] filed. build and docs ready`
