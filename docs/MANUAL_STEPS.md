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
| 2026-11-30 → **retired 2026-12-03** | ~~Generated-file patch `usb-log-cdc-forward`~~ in `generated/middleware/mx_usbx_device_cdc_acm.c` | Superseded by the app-owned USBX device initialization (next rows); the generated callbacks are no longer called. The file was restored to its pristine SHA-256 `6dd57a11…c70c` and the patch removed from `tools/apply_generated_patches.py` | Nothing to reapply |
| 2026-12-03 | **Generated-file patch `freertos-stack-overflow-forward`** in `generated/middleware/mx_freertos_app.c`: include `app_rtos_hooks.h`; generated `vApplicationStackOverflowHook()` body → `app_stack_overflow_hook()` (`app/Src/app_rtos_hooks.c`: records task handle and name in `g_stack_overflow`, masks interrupts, `BKPT` if a debugger is attached, halts; no USB) | CubeMX2 FreeRTOS `check_for_stack_overflow` = 2 (set via CLI) generates the hook as a non-weak infinite loop with no option to omit it; approved exception (AGENTS.md §2) | `pwsh tools/regenerate.ps1` (pinned SHA-256 pristine `4492113f…a654b`, patched `36001261…2fdd`; verified: deleted file → regenerated and re-patched identically) |
| 2026-12-03 | **App-owned USBX device initialization** `app/Src/usb_device.c` (`usb_device_init()` called from `app_main()` instead of the generated `app_usbx_init()`): USBX memory pool, descriptor registration of **two** CDC ACM functions, `ux_device_stack_initialize()`, two class registrations with per-port callbacks, manager task calling `ux_dcd_stm32_initialize()` and, since 2026-12-04, restarting the USBX device subsystem when every port has latched its write-timeout fault (public USBX/ST DCD API only) | CubeMX2 1.2.0 generates one CDC ACM instance only (USBX `device_class/cdc_acm_class` is a boolean; the template registers exactly one class). Prerequisite set in CubeMX2: USBX `core/applicative/usbx_device_generate_init_code` = `false` (removes the generated device thread). Approved exception (AGENTS.md §2) | User files, untouched by regeneration (verified 2026-12-03: tree unchanged, bit-identical ELFs). Never call the generated `app_usbx_init()` in addition. If CubeMX2 changes the descriptor library API or the USBX init sequence, update `usb_device.c` to match the new generated `app_usbx_device_init()` |
| 2026-12-03 | **Second CDC ACM endpoints** `app/Inc/usb_device.h`: notification IN 0x83, bulk OUT 0x03, bulk IN 0x84 | Not configurable in CubeMX2 (one CDC ACM instance) | Must match CubeMX2 `USB_DRD_FS.DEVICE` `basic/pma_settings` entries 6..8 (EP3 IN, EP3 OUT, EP4 IN); `usb_device_init()` refuses to start if a used endpoint has no valid buffer |
| 2026-12-03 | **PMA reservation** (CubeMX2 setting, documented here because it is a workaround): `pma_settings[0]` = EP7 OUT, 32 B → buffers start at 0x40 | CubeMX2 computes PMA addresses from a fixed base 0x20 (`usb_helpers.js`), but the buffer descriptor table occupies 8 B per endpoint number from 0x00; with EP4 in use its entry (0x20–0x27) would overlap the first buffer. EP7 is never opened, so the reservation entry only reserves space | CubeMX2 configuration; checked after every regeneration by `tools/apply_generated_patches.py` (`pma-bdt-reservation`) and at start-up by `usb_device_init()` (no buffer below 0x40, inside 2048 B, word-aligned, no overlap) |
| 2026-12-06 | **App-owned USB string framework** (`app/Src/usb_identity.c`, used by `usb_device.c`): serial number = 96-bit UID (`HAL_GetDeviceUniqueID()`, 24 hex digits); manufacturer/product from the CubeMX2 macros; interface strings (indices 4/5) set through `i_interface` of the interface handles | The ST descriptor library takes the serial number from a compile-time macro (no run-time hook) and CubeMX2 1.2.0 has no interface-string setting. Part of the approved app-owned USBX device initialization (AGENTS.md §2); no generated or vendor file changed. VID/PID/manufacturer/product stay CubeMX2 settings (USBX `device_descriptor_config`; manufacturer default `Spectral Labs`, product per project); `usbd_serial_number` is a placeholder. Explicitly allowed in AGENTS.md §2 ("App-owned USB string framework", 2026-12-07) | User files, untouched by regeneration (verified 2026-12-06). If the ST library changes its string indices 1..3, the `_Static_assert` in `usb_identity.c` fails the build. Standard: `docs/usb-device-identity.md` |
| 2026-12-08 | **Board modification (hardware): SB21 removed** on the NUCLEO-G564RE (MB2067) | Frees VREF+ (pin 28) from VDD so that VREFBUF can drive it (CubeMX2 VREFBUF `INT_VOLTAGE_REF`, 2.9 V). SB6 stays open | Not software: survives every regeneration. Another board needs the same change **before** this firmware runs on it. To return to VREF+ = VDD, refit SB21 **and** disable VREFBUF in CubeMX2 (`docs/baseline-configuration.md` §18.1) |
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
| DTS calibration clock (KNOWN_ISSUES #10) | **Accepted** 2026-12-06 for this experimental project (1.10 MHz, APB unchanged) |
| Production VID/PID (KNOWN_ISSUES #13) | pid.codes test PID 0x1209:0x0001 **approved 2026-12-07 for private in-house development**; choose ST sublicence, pid.codes PID (open source) or own VID before distribution |
| ADC/DMA error-injection tests | Deferred (2026-12-06) |
