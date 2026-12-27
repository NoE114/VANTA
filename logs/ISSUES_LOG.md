# ISSUES LOG — Project VANTA

Format: ID · symptom · root cause · fix · status. Reference IDs in commits and code comments.

---

## ISS-001 — Corrupted placeholders in legacy plan
- **Symptom:** `Valorant-Dumper/plan.md` repeats the token `fnv1a` in place of real signatures, class names, and design ideas (e.g. "Hook `fnv1a` for `fnv1a`").
- **Root cause:** Placeholder/hallucinated content written without verification against real Valorant/UE4 data.
- **Fix:** New plan (`PLAN.md`) requires signature verification and the `IMPORTS.md` ledger rule. Legacy file kept for history, superseded.
- **Status:** Open (mitigated by process).

## ISS-002 — Build target incomplete
- **Symptom:** `CMakeLists.txt` lists 4 sources; `src/esp.cpp` and `src/auth.cpp` exist but are not compiled.
- **Root cause:** Scaffold grew after CMake target was defined.
- **Fix:** Phase 0 — add both sources, restructure targets as components split.
- **Status:** Open.

## ISS-003 — Toolchain unverified
- **Symptom:** `vs_buildtools.exe` installer present at root and in `Valorant-Dumper/`; legacy LOGS.md says compiler install was pending. No `cl.exe` confirmation on record.
- **Root cause:** Install never verified/completed.
- **Fix:** Phase 0 — confirm `cl.exe` on PATH; reinstall/repair if needed.
- **Status:** Open.

## ISS-004 — Workspace not version controlled
- **Symptom:** Root is not a git repo despite scaffold having its own `.git`.
- **Root cause:** Work spread across directories without a unified repo.
- **Fix:** Phase 0 — `git init` at root, commit scaffold as baseline.
- **Status:** Open.