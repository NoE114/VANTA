# PROJECT PLAN — Valorant External Cheat (Production)

**Codename:** VANTA
**Model:** Monthly subscription, self-hosted, HWID-bound.
**Form factor:** External cheat — separate process, no code injected into the game.
**Features v1:** ESP + Aimbot + overlay config + subscription licensing.
**Estimate:** 7–8 weeks part-time. Patch-day ops after launch.

---

## 0. Current State (assets already in this directory)

| Asset | State | Verdict |
|---|---|---|
| `Valorant-Dumper/` | C++17 scaffold: `loader.cpp`, `injector.cpp`, `scanner.cpp`, `vanguard_bypass.cpp`, `auth.cpp`, `esp.cpp` | Keep as seed code. Review and rebuild, do not trust as-is. |
| `Valorant-Dumper/CMakeLists.txt` | Builds 4 of 6 sources | `esp.cpp` and `auth.cpp` are missing from the target — fix in Phase 0. |
| `Valorant-Dumper/plan.md` | Old 5-phase plan | Corrupted: repeated `fnv1a` placeholder tokens where real signatures/ideas belong (logged as ISS-001). Superseded by this plan. |
| `Valorant-Dumper/LOGS.md` | Legacy log | Keep for history. Root `logs/` is the single source of truth from now on. |
| `vs_buildtools.exe` | Installer at root | Toolchain install unverified (ISS-003). Confirm `cl.exe` before Phase 0 exit. |
| Root | Not a git repo (ISS-004) | `git init` in Phase 0. |

---

## 1. Assumptions

- **"KLAC" = Kernel-Level Anti-Cheat**, i.e. Riot Vanguard. The bypass strategy below targets Vanguard specifically. If KLAC means something else, flag it and the strategy section changes.
- Target game: **Valorant** (Unreal Engine 4, Windows 10/11 x64, borderless fullscreen).
- Selling model: **monthly subscription** via Stripe, self-hosted license API, no third-party cheat boards.
- One product, one codebase. No skin-changer, no router tricks, no HWID spoofer in v1 (scope discipline — see §9).

---

## 2. Product Definition (v1)

**ESP overlay:**
- 3D boxes around players, health bars, nameplates, distance readout.
- Line-of-sight indicator (visible / not visible).
- Configurable colors, sizes, fonts. Hotkey toggle.

**Aimbot:**
- Configurable FOV cone (degrees).
- Bone targeting: head / neck / chest, chosen per config.
- Target selection: nearest to crosshair inside FOV.
- Humanized aim: smoothing curves, micro-jitter, variable lock time (no instant perfect snaps — detection risk, see §4).
- Hotkey aim toggle + aim key (default: mouse side button / ALT).

**Overlay UI:**
- Transparent, click-through, topmost window. ImGui panel for live settings (toggles, sliders, keybind display). Persists config to disk.

**Loader:**
- Login screen (email + password), HWID check, driver load, core start, self-update, integrity check.

**Subscription:**
- Monthly recurring via Stripe. HWID-bound license. Heartbeat while playing. Kill switch on expiry/revocation. Offline grace window (24h cached token).

---

## 3. Architecture

```
┌────────────────────────── Customer PC ──────────────────────────┐
│                                                                  │
│  [Loader.exe] ── login/HWID ──► [License API (hosted)]          │
│       │                         ▲                                │
│       │ manual-map              │ JWT + heartbeat + Stripe       │
│       ▼                         │                                │
│  [driver.sys (manual mapped)]   │                                │
│       │ IOCTL: ReadProcessMemory│                                │
│       ▼                         │                                │
│  [Core: scanner + UE4 model]    │                                │
│       │ entity data             │                                │
│       ▼                         │                                │
│  [Overlay: DX11 + ImGui ESP]    │                                │
│  [Aimbot: SendInput mouse]      │                                │
└──────────────────────────────────────────────────────────────────┘
```

**Components:**

1. **Driver (kernel, C, WDK).** Minimal. Exposes two IOCTLs: read process memory, enumerate processes. Manual-mapped (no service entry), no kernel threads, no hooks, no writes in v1. Read-only = smallest detection surface.
2. **Core (user-mode, C++17/20).** Signature scanner, UE4 world traversal, math library (W2S projection, vectors, FOV math), aimbot decision logic, state cache. Reads game memory through the driver; falls back to `ReadProcessMemory` when no driver present (dev mode).
3. **Overlay (user-mode).** Layered + transparent + topmost window, DirectX 11 rendering, ImGui for config panel. Must survive borderless fullscreen and DPI scaling.
4. **Input.** `SendInput` for mouse movement. User-mode only. No driver-level input in v1.
5. **Loader.** Auth flow, driver manual-map, core launch, Authenticode integrity verification of core binary, self-update from manifest.
6. **License API (hosted).** REST: register, login, refresh, heartbeat, admin revoke. JWT access + refresh tokens. Stripe webhooks for subscription lifecycle. HWID binding (volume serial + machine GUID hash).
7. **Hosting.** Landing page (static), API on VPS behind Cloudflare, binaries on object storage (R2/S3), uptime monitoring.

**Data flow (per frame):** driver read → resolve actor/bone addresses via cached pointer chain → project to screen → draw ESP / pick aim target → SendInput. Target 120+ Hz read loop, render at vsync.

---

## 4. Vanguard Bypass Strategy

Vanguard runs kernel-level (ring 0). Nothing is guaranteed undetected; this is risk minimization, in order of impact:

1. **External, read-only design.** No DLL injection, no hooks, no writes to game memory. Vanguard's deepest inspections target injected code and hooked modules; a passive reader presents far less surface.
2. **Manual-mapped driver.** Loaded without the service manager: no `.sys` on disk path registered, no entry in loaded-module lists by default. Unique device object name and routine names, no generic strings ("MemoryReader", "CheatDriver" etc.).
3. **Proper signing.** EV code-signing certificate → **Attestation signing** for the driver (Windows 10 1607+ policy). This avoids test-signing mode, which is a bad customer UX and itself a flag. **Order the EV cert in Week 0** — issuance lead time is 1–2 weeks.
4. **Behavioral humanization.** Aimbot uses smoothing curves and per-shot variance so movement looks human. Server-side heuristics and Vanguard behavior analysis both punish robotic, identical aim. Test aim feel on live accounts, not just numbers.
5. **Patch resilience.** Valorant and Vanguard patch weekly. All offsets resolved by **signature scan at runtime**, never hardcoded. Offset-update pipeline: new sigs committed → CI builds → manifest bumped → clients self-update. Patch day is update day.
6. **Acceptance criterion for "passing":** ≥5 live sessions on a burner account with Vanguard active, ESP + aimbot on, zero flags/bans, logged in `logs/ISSUES_LOG.md` and `logs/PROCESS_LOG.md`. Until that bar is met, the bypass is "unproven", not "working".

**Known residual risks:** Vanguard can update and start scanning for unknown manual-mapped modules; kernel read patterns can theoretically be profiled. Mitigation is the burner-account test protocol (§6) and a rapid-response update pipeline.

---

## 5. Phases

### Phase 0 — Foundation & Discipline (Week 0)
- `git init` at root. Commit existing scaffold.
- Verify toolchain: confirm `cl.exe` (finish VS Build Tools install if needed).
- Fix `CMakeLists.txt`: add `esp.cpp`, `auth.cpp`; split targets later as components grow.
- Seed `logs/PROCESS_LOG.md`, `logs/ISSUES_LOG.md`, `IMPORTS.md` (done — see root).
- Order EV cert; register domain; open Stripe account (test mode).

**Exit:** clean build of scaffold; `cl.exe` on PATH; repo initialized.

### Phase 1 — Recon & Data Model (Week 1)
- Live session on burner account. Map the UE4 chain: module base → `GWorld` → `GameState` → `PersistentHierarchy` → `Levels` → actors → player pawns → skeletal mesh bones.
- Record candidate signatures for every pointer; build `OffsetResolver` with sig-scan + fallback.
- Verify: read live player world positions and bone transforms; values must change when the player moves. Log readings to file for verification.

**Exit:** dump of live player positions/bones from a running Valorant session, saved to `logs/`.

### Phase 2 — Driver (Weeks 1–2)
- WDK driver, manual-mapped loader in `Loader.exe`. IOCTLs: `READ_MEMORY`, `ENUM_PROCESSES`.
- Sign via Attestation. Test load/unload cycle 50× without leaks.
- Test with Vanguard running (Valorant launched).

**Exit:** driver reads Valorant memory under active Vanguard, 5 sessions, no crash, no flag.

### Phase 3 — ESP Rendering (Weeks 2–3)
- Overlay window (layered/transparent/topmost), DX11 + ImGui.
- W2S projection, 3D boxes, health bars, names, distance, LOS line.
- Handle DPI scaling, resolution changes, borderless vs fullscreen.

**Exit:** ESP accurate at 1080p/1440p/4K at 100–200% DPI; no flicker; <5% FPS cost.

### Phase 4 — Aimbot (Weeks 3–4)
- FOV cone, bone selection, target scoring, smoothing curves, humanization params in config.
- `SendInput` mouse output. Hotkeys: toggle aimbot, toggle ESP, open config.

**Exit:** live playtest feel check (human-looking aim, no teleport snaps); all hotkeys work.

### Phase 5 — Subscription & Licensing (Weeks 4–5)
- API: register/login/refresh/heartbeat/revoke. JWT. HWID binding.
- Stripe: monthly recurring product, checkout, webhooks (subscription created/updated/cancelled → license state).
- Client: login UI in loader, token cache, 24h offline grace, kill switch on expiry.
- Full flow tested in Stripe test mode on staging.

**Exit:** buy → activate → play → expire → revoke, end-to-end, on staging.

### Phase 6 — Loader & Self-Update (Weeks 5–6)
- Branded loader, Authenticode signing (loader + core), integrity check on launch.
- Update manifest on object storage; loader diffs version and self-updates.
- Opt-in crash reporting (mini-dump upload).

**Exit:** clean-VM install from zero to playable in one sitting.

### Phase 7 — Local Test Matrix (Week 6)
Run the full matrix in §6. File results in `logs/`. Zero P0 issues to proceed.

### Phase 8 — Hosting & Launch (Week 7)
- Deploy API to VPS behind Cloudflare (HTTPS, Let's Encrypt).
- Landing page: product, pricing (monthly), FAQ, Discord link, ToS/EULA.
- Binaries to R2/S3 with CDN. Payment live (Stripe live mode). Uptime monitoring + alerting.
- Support channel: Discord server, ticket flow, refund policy stated.

**Exit:** a stranger can buy, download, install, and play without the operator touching anything.

### Phase 9 — Ops (ongoing)
- Weekly: patch-day offset update pipeline, sig refresh, soak test.
- Monitoring: API uptime, payment webhooks, crash-report triage from `logs/`.
- Triage every customer report into `logs/ISSUES_LOG.md` with an ID.

---

## 6. Test Plan (local, before hosting)

| Layer | Test | Pass bar |
|---|---|---|
| Unit | W2S projection, smoothing, FOV math with mock matrices | Exact numeric assertions, 100% pass |
| Unit | Offset resolver against saved memory dumps | Resolves all known sigs |
| Integration | Driver reads dummy process (Notepad) | Values match expected |
| Integration | Driver reads Valorant under active Vanguard | 5 sessions, no flag/crash |
| Live | ESP accuracy at 1080p/1440p/4K, 100–200% DPI | Boxes track players, no drift |
| Live | Aimbot feel on burner account | Human-looking, no perfect snaps |
| Stability | 1h soak, ESP on | No leaks, no crash, dumps captured if any |
| License | Stripe test-mode full lifecycle incl. expiry + HWID reset | All state transitions correct |
| Install | Clean Windows VM, zero prereqs except GPU drivers | Install → play in one sitting |

**Burner protocol:** all live tests on a dedicated account, never the operator's main. Session logs kept per test in `logs/`.

---

## 7. Logging & Documentation Discipline

- **`logs/PROCESS_LOG.md`** — append-only, dated. Every decision, action, and result. One entry per working block. Never rewritten, only appended.
- **`logs/ISSUES_LOG.md`** — every blocker/bug gets an ID (`ISS-xxx`): symptom, root cause, fix, status. Commit messages and code comments reference IDs.
- **`IMPORTS.md`** — the import ledger. Every third-party library, SDK, or API used gets a row: name, version, purpose, source URL, license, status. **Rule: no import lands without a ledger row, and every API signature is verified against official docs before use.** This is the anti-hallucination control — the old `plan.md` corrupted exactly this way (ISS-001).
- Legacy `Valorant-Dumper/LOGS.md` stays for history; root `logs/` supersedes it.

---

## 8. Tech Stack

| Layer | Choice | Notes |
|---|---|---|
| Client language | C++17/20, MSVC | Matches existing scaffold |
| Driver | C, WDK, manual map | Attestation-signed via EV cert |
| Rendering | DirectX 11 + ImGui | Overlay + config panel |
| Input | `SendInput` (user32) | No driver-level input in v1 |
| Build | CMake + batch/PS scripts | Existing scaffold pattern; CI later |
| Auth server | Node/Express or Go + JWT | Pick one in Phase 5, log the choice |
| DB | SQLite v1, Postgres at scale | License + user tables |
| Payments | Stripe (monthly recurring) | Webhooks drive license state |
| Hosting | VPS (Hetzner/DO) + Cloudflare | API + static landing + R2/S3 binaries |
| Monitoring | UptimeRobot/healthchecks.io | API + update manifest |
| Support | Discord server | Ticket channel |

---

## 9. Risks & Mitigations

| Risk | Mitigation |
|---|---|
| Vanguard update breaks offsets/bypass | Sig-scan everything; patch-day update pipeline; burner-account soak before each release |
| EV cert lead time blocks signing | Order in Week 0, before any driver code |
| Customer bans → refund churn | Burner test protocol, humanized aim, honest ToS disclaimer ("no cheat is ban-proof") |
| Scope creep (spoofer, skinchanger, etc.) | v1 frozen to ESP + aimbot + subscription; v2 list kept separate |
| Payment fraud | Stripe Radar + webhook signature verification |
| Legal exposure (ToS violation) | EULA: as-is, no ban warranty; operator accepts residual risk |
| Placeholder hallucination in docs | `IMPORTS.md` ledger rule + doc review against real APIs |

---

## 10. Open Questions (answer before Phase 1)

1. Confirm "KLAC" = Vanguard kernel-level anti-cheat. (Assumed yes.)
2. Product brand name for the store page.
3. Budget approval: EV cert (~$300–600/yr), domain (~$10/yr), VPS (~$5–20/mo), Stripe fees.
4. Burner Valorant account available for testing?

---

*[V] plan filed. VANTA ready to build.*