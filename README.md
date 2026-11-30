# NUCLEO-G564RE experimental firmware (STM32G5 reference project)

Reference implementation for STM32G5 firmware with **STM32CubeMX2 + HAL2 + FreeRTOS +
USBX (USB FS CDC ACM)**, **CMake + Arm GCC**, **VS Code**, and **STM32Cube for
Agentic AI** with Claude Code.

> **Status: Phase 2 complete. CubeMX2 baseline configured, generated, built and
> regeneration-tested.** No application code yet: USBX and the FreeRTOS scheduler are
> configured and generated but not yet started from `main.c`. The board has not been programmed.

- Development rules (mandatory): [AGENTS.md](AGENTS.md)
- Claude Code entry point: [CLAUDE.md](CLAUDE.md)
- Baseline configuration, clocks, priorities, memory, errata: [docs/baseline-configuration.md](docs/baseline-configuration.md)
- Environment validation (Phase 1–3 and native integration): [docs/environment-validation-2026-11-29.md](docs/environment-validation-2026-11-29.md)
- Manual configuration log and pending decisions: [docs/MANUAL_STEPS.md](docs/MANUAL_STEPS.md)

## Repository layout

| Path | Owner | Content |
|---|---|---|
| `nucleo_g564re.ioc2` | CubeMX2 | **Authoritative** hardware/middleware configuration (never edit by hand) |
| `main.c`, `main.h` | user (`user_code`) | Application entry point (minimal) |
| `CMakeLists.txt` | CubeMX2 + user stubs | Top-level build; add user sources in the stub sections |
| `generated/`, `cmake/`, `CMakePresets.json` | CubeMX2 (`generated`) | HAL init, FreeRTOS/USBX configuration and glue, toolchain/flags |
| `user_modifiable/` | CubeMX2 (`RTE`) | Startup, linker script, `system_stm32g5xx.c` |
| `stm32g5xx_drivers/`, `stm32g5xx_dfp/`, `arch/`, `middleware/`, `utilities/`, `misc/` | vendor (`pack`) | HAL2/LL, device pack, CMSIS, FreeRTOS, USBX, syscalls (never edit) |
| `app/` (planned) | user | Application modules |
| `reference/NucleoG5_test.ioc2` | – | Earlier test project, reference only |
| `.claude/`, `.cube-ai/`, `.mcp.json`, `.settings/`, `.vscode/` | ST tooling | Agentic AI deployment, tool locks, IDE integration |

Ownership is recorded by CubeMX2 in `.settings/exported-files.json`.

## Target hardware

| Item | Value | Source |
|---|---|---|
| Board | NUCLEO-G564RE (MB2067) | ST-LINK board name, user confirmation |
| MCU | STM32G564RET3, device ID 0x44A Rev A, Cortex-M33 + FPU, 512 KB flash, 112 KB SRAM | cubeprog |
| Debugger | On-board STLINK-V3EC, FW V3J17M11 | cubeprog `list_stm32_devices` |
| ST-LINK VCP | COM3 on the PC; target pins **PA2/PA3** (`DBG_VCP_TX/RX`), drivable by USART2 or LPUART1 (not enabled) | MX2 board pack, ST examples |
| Native USB FS | PA11 `USB_FS_N` / PA12 `USB_FS_P`, USB Type-C user connector (SNK, FS) | MX2 board pack, DB2196 |
| User LED / button | LD1 green on PG3 (active high) / B1 on PC13 | MX2 mounted parts, ST example 13240 |

Unverified (UM3659 not retrievable yet): VCP solder bridges, Type-C CC/VBUS termination, HSE fit.
See [docs/baseline-configuration.md §7](docs/baseline-configuration.md#7-board-configuration-nucleo-g564re-mb2067).

## Firmware configuration summary

- SYSCLK **280 MHz** (HSI 64 MHz → PLL1 /32 ×280 /2); AHB 280 MHz, APB1/2/3 140 MHz.
- USB kernel clock **HSI48** with **CRS** (USB SOF sync source); see the CRS limitation below.
- FreeRTOS 11.3.1: preemptive, 1 kHz tick on SysTick, FPU enabled, HEAP_4 32 KiB, max syscall IRQ priority 5.
- HAL time base: TIM6 (priority 15).
- USB_DRD_FS device (IRQ priority 6) + USBX 6.5.1 in FreeRTOS mode, CDC ACM class, 10 KiB USBX pool.
- GPIO: PG3 `USER_LED` output; PC13 `USER_BUTTON` input pull-down with EXTI both edges (priority 10).
- No UART, no DMA, no HSE/LSE enabled.

## Environment inventory (Windows 11, 2026-11-29)

| Tool | Version | Notes |
|---|---|---|
| STM32CubeCLI (`cube`) | 0.12.0 | from VS Code extension `stm32cube-ide-core` 1.6.0 |
| STM32CubeMX2 (headless) | 1.2.0 | `cube --with 1.2.0 mx`; GUI 1.2.0/1.1.2 also installed |
| STM32CubeProgrammer | 2.24.0+st.1 (bundle, used by cubeprog MCP) | CubeCLT 2.21.0 first on PATH (unused) |
| GNU Arm GCC | **14.3.1+st.2** (bundle) | CubeCLT GCC 13.3.1 on PATH is not used |
| CMake / Ninja | **4.0.1+st.3 / 1.13.1+st.1** (bundles, via `cube cmake`) | PATH `cmake` = Nordic NCS 3.21 (too old, never use) |
| Packs | DFP 2.0.0, HAL2 drivers 2.0.0, board 2.0.0, CMSIS 6.3.0, syscalls 2.0.2, **FreeRTOS 2.2.0**, **USBX 2.2.0** | FreeRTOS/USBX installed in Phase 2 with approval |
| STM32Cube for Agentic AI | installer 1.1.1, 9 contexts (beta) | `doctor`: READY |
| VS Code | 1.148.0 | STM32CubeIDE for VS Code 3.12.0 |
| DebugMCP (`ozzafar.debugmcpextension`) | 2.4.4, MIT, Microsoft (DevLabs) | installed outside the agent sessions on 2026-11-29; serves loopback `localhost:3001`; MCP tools load natively |
| Claude Code | 2.1.318 CLI / 2.1.332 VS Code extension | |
| Python / Git / Node | 3.13.2 / 2.42.0 / 22.14.0 | |

## Build and regeneration

All commands from the workspace root, PowerShell.

```powershell
# Configure + build (ST bundles only: CMake 4.0.1, Ninja 1.13.1, GCC 14.3.1)
cube cube-agentic-ai-build --check-project "C:/Projects/stm32/nucleo_g5_claude"   # expect READY
cube cmake -S . --preset debug_GCC_NUCLEO-G564RE
cube cmake --build build/debug_GCC_NUCLEO-G564RE
# Output: build/debug_GCC_NUCLEO-G564RE/nucleo_g564re.elf (+ .map)

# Validate the CubeMX2 configuration (read-only)
cube --with 1.2.0 mx ide-project status -p "C:/Projects/stm32/nucleo_g5_claude/nucleo_g564re.ioc2"
cube --with 1.2.0 mx clock get-clock-status -p "C:/Projects/stm32/nucleo_g5_claude/nucleo_g564re.ioc2"
cube --with 1.2.0 mx composer list-project-fixes -p "C:/Projects/stm32/nucleo_g5_claude/nucleo_g564re.ioc2"

# Regenerate after a configuration change (exact options required by ST's generate skill)
cube cube-agentic-ai-mx2-skill --check-generate -p "C:/Projects/stm32/nucleo_g5_claude/nucleo_g564re.ioc2"
cube --with 1.2.0 mx ide-project generate -p "C:/Projects/stm32/nucleo_g5_claude/nucleo_g564re.ioc2" --format CMake --destination "C:/Projects/stm32/nucleo_g5_claude" --force --diff overwrite_with_backup --source include-packs-from-local --build-target ".debug_GCC+NUCLEO-G564RE"
cube --with 1.2.0 mx project save -p "C:/Projects/stm32/nucleo_g5_claude/nucleo_g564re.ioc2"
git status   # review every change; commit .ioc2 and generated output together
```

Regeneration-safety result for the baseline (`632bc69`): an unchanged regeneration produced no Git
difference, and a clean rebuild produced a bit-identical ELF.

Results: 0 warnings / 0 errors. Flash 36.7 KiB (7.2 %), RAM 3.5 KiB (3.1 %). The RAM figure excludes
the FreeRTOS heap and USBX pool, which the linker discards until `main.c` starts them.

## Known limitations (details in docs/baseline-configuration.md §9)

1. CubeMX2 1.2.0 does not generate `HAL_CRS_StartSync()` / `HAL_CRS_EnableAutoTrimming()`, so as
   generated, HSI48 is not trimmed to the USB SOF.
2. The generated `main.c` does not call `app_usbx_init()` or `vTaskStartScheduler()`.
3. USB errata ES0656 §2.18.1: HAL2 contains a 10-iteration delay before reading the RX count/PMA
   (`USB_DRD_RX_PMA_CNT`); whether it reaches 800 ns is unverified.
4. Board manual UM3659 could not be downloaded; some board facts are unverified.

## Reproducing the agent environment

```powershell
cube agentic-ai doctor "C:\Projects\stm32\nucleo_g5_claude" --vscode-profile Default   # expect READY
```

On a fresh clone, `setup` refuses the already-deployed folder. Use
`cube agentic-ai project-deploy-installed . --agentic-system claude-code --ide vscode` then
`cube agentic-ai doctor . --fix`. Restart Claude Code in the folder and approve the project MCP
servers (`cubeprog`, `stm32-sidekick-kb`, `stm32-errata-hunter`, `debugmcp`). VS Code must be
running with DebugMCP active for `debugmcp` to connect.

Licenses accepted with user approval: ST SLA0044 Rev 6, SLA0048 Rev 6, BSD-2/3-Clause, MIT
(agentic AI bundles, 2026-11-29); FreeRTOS 2.2.0 and USBX 2.2.0 packs, both MIT (Phase 2).
