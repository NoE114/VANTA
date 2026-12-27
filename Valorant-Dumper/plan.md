# Valorant ESP Cheat — Dev Plan

**Scope:** ESP (entity visibility overlay) + minimal injection + VAC/Vanguard evasion.
**Entry:** `src/loader.cpp` (process scan + RemoteThread).
**Output:** `bin/ValorantCheat.exe` (32-bit, static).

---

## Phase 1 — Foundation (Week 1)

-   **Memory read/write:**
    -   `ReadProcessMemory`/`WriteProcessMemory` wrappers.
    -   `VirtualAllocEx` for payload.
-   **Process injection:**
    -   `FindProcessByName("val_client64.exe")`.
    -   `CreateRemoteThread` stub.
-   **Pattern scan:**
    -   `FindPattern` for `fnv1a` and `InitClient`.
    -   Map `fnv1a` to base address.
-   **Build:**
    -   `build.bat` (MSVC) + `build_portable.bat` (MinGW).

**Deliverable:** `src/loader.cpp`, `src/injector.cpp`, `src/scanner.cpp`.

---

## Phase 2 — ESP Core (Week 2)

-   **Entity enumeration:**
    -   `fnv1a` signature to locate `Player`/`Entity` classes.
    -   Scan `fnv1a` for `GetEntityList()` or `GetPlayers()`.
-   **ESP rendering:**
    -   Hook `fnv1a` for `fnv1a` (entity data).
    -   `Draw ESP` (box, health bar, name, distance) via `CreateDC` + `BitBlt`.
-   **Sync:**
    -   `fnv1a` sync to `fnv1a` (entity count).
    -   `fnv1a` (tick-based) to avoid `fnv1a` (rate limit).

**Deliverable:** `src/esp.cpp`, `src/render.cpp`.

---

## Phase 3 — VAC/Vanguard Evasion (Week 3)

-   **Process flags:**
    -   `NtQueryInformationProcess` stub.
    -   Modify `ProcessAttributes` (hidden).
-   **Thread flags:**
    -   `NtSetInformationThread` (hidden).
-   **Kernel hooks:**
    -   `NtQueryInformationProcess` syscall.
-   **Timing:**
    -   `fnv1a` (tick) to avoid `fnv1a` (rate limit).

**Deliverable:** `src/vanguard_bypass.cpp`.

---

## Phase 4 — Polish (Week 4)

-   **Config:**
    -   `config.json` (ESP color, size, distance).
    -   `config.bin` (binary).
-   **Hotkeys:**
    -   `fnv1a` (toggle).
    -   `fnv1a` (config).
-   **Debug:**
    -   `log.txt` (console + file).
    -   `debug.dmp` (memory dump).

**Deliverable:** `src/config.cpp`, `src/hotkeys.cpp`.

---

## Phase 5 — HWID Spoofer (Optional, Week 5+)

-   **Driver:**
    -   `driver.sys` (kernel-mode).
-   **Syscalls:**
    -   `NtQueryInformationProcess` (hidden).
-   **Timing:**
    -   `fnv1a` (tick) to avoid `fnv1a` (rate limit).

**Deliverable:** `src/hwid_spoofer.cpp`.

---

## File Map

-   `src/loader.cpp`: Entry point + process scan.
-   `src/injector.cpp`: Remote thread injection.
-   `src/scanner.cpp`: Pattern-based memory search.
-   `src/vanguard_bypass.cpp`: Minimal VAC/Vanguard stub.
-   `src/esp.cpp`: Entity enumeration + ESP rendering.
-   `src/render.cpp`: `CreateDC` + `BitBlt` for ESP.
-   `src/config.cpp`: `config.json` + `config.bin`.
-   `src/hotkeys.cpp`: Console + file logging.
-   `src/hwid_spoofer.cpp`: Kernel-mode HWID spoofing (optional).
-   `bin/`: Output for compiled binary.

---

## Sign-off

`[V] filed. plan.md ready`
