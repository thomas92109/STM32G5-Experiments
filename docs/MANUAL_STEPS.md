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

No generated, vendor or RTE file has been edited by hand. All hardware and middleware settings were
applied with the CubeMX2 CLI (see `docs/baseline-configuration.md` §2).

## Pending decisions

| Item | Status |
|---|---|
| CRS start (`HAL_CRS_StartSync` + `HAL_CRS_EnableAutoTrimming`) in a user implementation of the weak `post_system_init_hook()` | Proposed; awaiting approval (CubeMX2 1.2.0 limitation) |
| `main.c` integration: `app_usbx_init()` + `vTaskStartScheduler()` | Next phase (application code) |
| USB errata 2.18.1: `USB_DRD_RX_PMA_CNT=<N>` via the top-level `CMakeLists.txt` stub | Proposed; needs an on-target measurement (requires authorization to connect) |
| FreeRTOS stack-overflow check / malloc-failed hook | Recommended with the first application tasks (needs user hook functions) |
| CDC ACM transmission mode (blocking write in a dedicated TX task vs. enabling the callback transmission API) and USBX non-control timeout (50 s) | Decide in the logging phase |
| UM3659 board manual (VCP solder bridges, Type-C CC/VBUS, HSE fit) | Retry `cube cube-agentic-ai-st-docs download --doc-id UM3659` |
| DebugMCP | Installed (2.4.4) outside the agent sessions; confirm it was intended |
