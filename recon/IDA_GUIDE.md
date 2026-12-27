# IDA GUIDE — for the operator

No reverse-engineering knowledge required. You do three tasks. Everything technical after that is mine. **Read-only: never edit anything inside IDA.**

## Task A — launch the game (2 minutes)
1. Launch VALORANT on the burner account.
2. Get into a match or the Practice Range so the world loads (main menu is enough to start).
3. Tell me "game up". I run the live probe myself (process name, window class, module base). You touch nothing technical.

## Task B — open the binary in IDA (5 minutes of your time, analysis is automatic)
1. Open IDA Pro (64-bit). If it asks about processor type, accept the default (MetaPC / x86-64).
2. File → Open… and paste:
   `C:\Riot Games\VALORANT\live\ShooterGame\Binaries\Win64\VALORANT-Win64-Shipping.exe`
3. Accept every default dialog. Wait for the auto-analysis progress bar at the bottom-right to finish (10–40 minutes on a big binary). Don't close IDA while it runs.

## Task C — capture four things, save them under `recon/ida/`
1. **Strings:** View → Open subviews → Strings (or Shift+F12). In the filter box type each term below; screenshot the result list (Win+Shift+S) and save as:
   - `recon/ida/strings_unrealwindow.png`
   - `recon/ida/strings_playercontroller.png`
   - `recon/ida/strings_skeletalmeshcomponent.png`
   - `recon/ida/strings_gworld.png`
2. **Imports:** View → Open subviews → Imports. Screenshot the top of the list → `recon/ida/imports.png`
3. **Local types:** View → Open subviews → Local types. Screenshot any UE4-looking struct/class names → `recon/ida/types.png`
4. **Save the database:** File → Save As… → name it `VANTA_2026-12-27.i64` (or `.bam` if IDA 9 asks) into `recon/ida/`.

That's it. Don't worry about what the answers mean.

## What I do with your captures
- Strings confirm UE4 class names → they become signature targets.
- Imports confirm this is the shipping UE4 build.
- The saved `.i64`/`.bam` lets you reopen the same analysis on patch day without re-analyzing.
- Everything gets cross-checked against live memory before it touches code (ledger rule in `recon/VALORANT_RECON.md`).

## Why each step (plain English)
- **Strings:** text baked into the program. Internal class names survive compilation. A photo proving "PlayerController" exists lets us anchor live-memory searches to it.
- **Imports:** the list of Windows functions the game borrows. Confirms a normal Windows build and reveals system DLLs (guides our overlay renderer choice).
- **Local types:** data structures IDA recognizes. Unreal's U*/F* naming families tell us which offset families to hunt.
- **Save project:** analysis costs 10–40 minutes; the saved database makes patch-day restarts instant.
- **Read-only rule:** we are observers, not authors. Editing IDA's view changes nothing in the game and pollutes our own analysis.