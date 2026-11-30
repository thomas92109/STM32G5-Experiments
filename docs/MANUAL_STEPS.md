# Manual configuration steps

Every configuration step not performed by an official ST code generator is recorded here:
what was done, why, and how to reapply it.

| Date | Step | Why | Reapply |
|---|---|---|---|
| 2026-11-29 | `git init -b main`; `.gitignore`; baseline commit | Version control required by AGENTS.md | `git clone` |
| 2026-11-29 | `.gitattributes` with `* -text` | Prevent CRLF/LF conversion (global `core.autocrlf=true`) so regeneration diffs are byte-exact | Committed |
| 2026-11-29 | `CLAUDE.md` with ST's `hostInstructionUpdate` statement + `@AGENTS.md` | Required by `cube agentic-ai setup` | Committed |
| 2026-11-29 | `machine-catalog.json` git-ignored | Machine-specific output of `machine-discovery` | Ignored |
| 2026-11-29 | `git mv NucleoG5_test.ioc2 reference/` | Workspace root must hold only the active `.ioc2` (ST MX2 rule 11 / journey step 1) | Committed |
| 2026-11-29 | `*_bckp` git-ignored | CubeMX2 `--diff overwrite_with_backup` keeps replaced files as `<file>_bckp` | Ignored |
| 2026-11-30 | **Generated-file patch `usb-log-cdc-forward`** in `generated/middleware/mx_usbx_device_cdc_acm.c`: include `usb_log_cdc_hooks.h`; `usbd_cdc_acm_activate()` → `usb_log_cdc_activated()`; `usbd_cdc_acm_deactivate()` → `usb_log_cdc_deactivated()` | CubeMX2 1.2.0 generates these callbacks as non-weak stubs, the only place USBX hands over the CDC ACM instance; approved exception (AGENTS.md §2) | `pwsh tools/regenerate.ps1` (runs `tools/apply_generated_patches.py`; pinned SHA-256 pristine `6dd57a11…c70c`, patched `4af216f6…fb73`) |
| 2026-11-30 | `CMakeLists.txt` user stubs: `app/Src/*.c`, `app/Inc` | Documented user build integration | Preserved by CubeMX2 (verified in regeneration test) |
| 2026-11-30 | `main.c` (user_code): `#include "app_main.h"`, `app_main()` | Start USBX and FreeRTOS from user code | Preserved by CubeMX2 |
| 2026-11-30 | `post_system_init_hook()` in `app/Src/clock_recovery.c` | Start CRS (CubeMX2 1.2.0 cannot) | User file, weak-hook override |
| 2026-11-30 | `CMakeLists.txt` user stub `target_link_options`: `"SHELL:-u _printf_float"` | Link newlib-nano float formatting (`%f %e %g`); no CubeMX2 setting exists | Preserved by CubeMX2 (verified); checked by `tools/apply_generated_patches.py` (`printf-float-link`) |
| 2026-11-30 | **RTE edit** `user_modifiable/Device/STM32G564RET3/stm32g564xe_flash.ld`: `HEAP_SIZE` 0x200 → **0x1000** | newlib heap for `_dtoa_r` (float formatting); no CubeMX2 setting exists | Preserved by CubeMX2 while its generated content is unchanged (verified); checked by `tools/apply_generated_patches.py` (`newlib-heap-size`); if lost, restore from `*_bckp` / Git |

All other hardware and middleware settings are applied with the CubeMX2 CLI
(see `docs/baseline-configuration.md` §2). No vendor or RTE file has been edited.

## Pending decisions

| Item | Status |
|---|---|
| USB errata 2.18.1: `USB_DRD_RX_PMA_CNT=<N>` via the top-level `CMakeLists.txt` stub | Proposed (≈ 30); needs an on-target DWT measurement (requires authorization to connect) |
| Production fix for KNOWN_ISSUES #1 (disconnect race) and #2 (timeout resynchronization) | Report to ST (`stm32_mw_usbx`); evaluate full USBX device-stack restart |
| FreeRTOS stack-overflow check / malloc-failed hook | Recommended before longer hardware tests (needs user hook functions) |
| UM3659 board manual (VCP solder bridges, Type-C CC/VBUS, HSE fit) | Retry `cube cube-agentic-ai-st-docs download --doc-id UM3659` before the first USB test |
| DebugMCP | Installed (2.4.4) outside the agent sessions; confirm it was intended |
