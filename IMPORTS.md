# IMPORTS LEDGER — Project VANTA

**Rule:** no import lands without a row here. Every API signature is verified against official docs before use. Status: `planned` → `verified` → `in use` → `retired`.

| Name | Version | Purpose | Source | License | Status |
|---|---|---|---|---|---|
| MSVC (VS Build Tools) | 2022 | Client + driver compilation | visualstudio.microsoft.com | Proprietary (free tools) | planned (ISS-003) |
| WDK | matches OS build | Kernel driver API | learn.microsoft.com | Free | planned |
| DirectX 11 (d3d11) | Windows SDK | Overlay rendering | Windows SDK | Free (OS component) | planned |
| ImGui | latest stable | Config panel UI | github.com/ocornimg/imgui | MIT | planned |
| SendInput (user32) | Windows API | Aimbot mouse output | learn.microsoft.com | Free (OS API) | planned |
| Stripe | API v2024+ | Monthly subscription billing | stripe.com/docs | Paid (fees) | planned |
| JWT lib (server) | TBD in Phase 5 | Token auth | TBD | TBD | planned |
| Cloudflare | n/a | DNS/CDN/SSL for API + landing | cloudflare.com | Free tier | planned |
| Object storage (R2/S3) | n/a | Binary distribution | cloudflare.com / aws.amazon.com | Paid | planned |

*Add rows as dependencies are actually pulled. Verify each before marking `in use`.*