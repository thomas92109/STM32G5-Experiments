# NUCLEO-G564RE experimental firmware (STM32G5 reference project)

Reference setup for STM32G5 firmware built with **STM32CubeMX2 + HAL2 + FreeRTOS +
USBX (USB FS CDC ACM)**, **CMake + Arm GCC**, **VS Code**, and **STM32Cube for
Agentic AI** with Claude Code.

> Status: **Phase 1–3 complete (environment only).** No application firmware has
> been generated, and the board has not been programmed.

- Development rules: [AGENTS.md](AGENTS.md) (mandatory)
- Claude Code entry point: [CLAUDE.md](CLAUDE.md)
- Validation evidence (commands and responses): [docs/environment-validation-2026-11-29.md](docs/environment-validation-2026-11-29.md)
- Manual configuration log: [docs/MANUAL_STEPS.md](docs/MANUAL_STEPS.md)

## Target hardware

| Item | Value | How it was established |
|---|---|---|
| Board | NUCLEO-G564RE | ST-LINK board name + user confirmation |
| MCU | STM32G564RET3 (Device ID `0x44A`, Rev A, Cortex-M33, 512 KB NVM) | CubeProgrammer connect via cubeprog MCP |
| Probe | On-board STLINK-V3, FW `V3J17M11`, SN `0048004C3335511233363834` | `list_stm32_devices` |
| ST-LINK VCP | COM3 (LPUART1 on the MCU side, per ST mx2 skill) | Windows PnP + cubeprog listing |

## Environment inventory (Windows 11, 2026-11-29)

### ST tools

| Tool | Version | Location / invocation | Used for |
|---|---|---|---|
| STM32CubeCLI (`cube` wrapper) | 0.12.0 | VS Code extension `stm32cube-ide-core` 1.6.0 (on PATH); also `~/.local/stm32cube/bin/cube.exe` | Entry point to all bundles |
| STM32CubeMX2 (headless bundle) | 1.2.0 (`stm32cubemx-application`) | `cube --with 1.2.0 mx ...` | **Authoritative** project config/generation |
| STM32CubeMX2 (GUI installs) | 1.2.0 and 1.1.2 | `%LOCALAPPDATA%\STMicroelectronics\STM32CubeMX2_*` | Optional manual inspection |
| STM32CubeProgrammer (bundle) | 2.24.0+st.1 | used by cubeprog MCP | Flash/inspect (via MCP only) |
| STM32CubeProgrammer (CubeCLT) | 2.21.0 | `C:\ST\STM32CubeCLT_1.20.0` (first on PATH) | Not used by agents |
| STM32CubeCLT | 1.20.0 (also 1.16.0, legacy dir) | `C:\ST\` | Legacy; not required |
| ST-LINK GDB server (bundle) | 7.14.0+st.2 | `cube stlink-gdbserver` | Debug |
| GNU Arm GCC (bundle) | 14.3.1+st.2 | selected by CubeMX2 (`cmake/GCC.14.3.1.cmake`) | Build |
| GNU Arm GCC (CubeCLT, on PATH) | 13.3.1 (13.3.rel1.20250523) | `C:\ST\STM32CubeCLT_1.20.0\GNU-tools-for-STM32` | Not used by CubeMX2 1.2.0 projects |
| ST Arm Clang | 19.1.6 | CubeCLT / bundle | Not used |
| CMake (bundle) | **4.0.1** | `cube cmake` | Build (**required**, projects need ≥ 3.30) |
| Ninja (bundle) | 1.13.1 | `cube ninja` | Build |
| Pack manager | 0.6.2 | `cube pack` / `cube mx pack-manager` | Packs |

> ⚠ `cmake` on PATH resolves to **Nordic NCS CMake 3.21** (`C:\ncs\toolchains\...`),
> then CubeCLT CMake 3.28. Both are too old for CubeMX2 1.2.0 projects. Always use `cube cmake`.

### Software packs (`%LOCALAPPDATA%\stm32cube\packs`)

| Pack | Version | State |
|---|---|---|
| `stm32g5xx_dfp` | 2.0.0 | installed |
| `stm32g5xx_hal_drivers` (HAL2) | 2.0.0 | installed |
| `nucleo-g564re_hw-board` | 2.0.0 | installed |
| `stm32cubemx2_templates_no_os_stm32g5` | 2.0.0 | installed |
| `CMSIS` | 6.3.0 | installed |
| `syscalls` | 2.0.2 | installed |
| board part packs (`led`, `button`, `crystal`, `esd`, `st-link`, `mcp2562fd`) | various | installed |
| **`freertos`** | **2.2.0** | **available, not installed** (compatible) |
| **`usbx`** | **2.2.0** | **available, not installed** (compatible) |
| `basic_stdio` | 2.1.0 | available, not installed |

### Other tools

| Tool | Version |
|---|---|
| VS Code | 1.148.0 |
| STM32CubeIDE for VS Code (`stmicroelectronics.stm32-vscode-extension`) | 3.12.0 (+ `stm32cube-ide-*` 1.6.x, build-cmake 1.48.0) |
| Cortex-Debug | 1.12.1 |
| Claude Code (CLI / VS Code extension) | 2.1.318 / 2.1.332 |
| Python | 3.13.2 (`C:\Python313`) |
| Git | 2.42.0.windows.2 |
| Node.js | 22.14.0 (system); 24.22.1 bundled for cube |

### STM32Cube for Agentic AI (project-scoped)

Installer `cube-agentic-ai-installer` 1.1.1 (latest online, beta). Contexts deployed into this folder:

| Context bundle | Version | Mechanism | Status |
|---|---|---|---|
| installer (housekeeping, doctor) | 1.1.1 | skills + `cube agentic-ai` CLI | OK |
| cube-wrapper (STM32CubeCLI) | 1.0.3 | skill + CLI | OK |
| mx2-skill (STM32CubeMX2) | 1.1.1 | skills + rule + CLI (`cube cube-agentic-ai-mx2-skill`, `cube --with 1.2.0 mx`) | OK (tested) |
| esw (embedded software, HAL2/LL, examples) | 1.1.2 | skills + CLI (`cube cube-agentic-ai-esw`) | OK (tested) |
| st-docs (official ST documentation) | 1.1.0 | skills + CLI (`cube cube-agentic-ai-st-docs`) | OK (tested) |
| build | 1.1.1 | skills + CLI (`cube cmake`) | Installed; needs a generated project to test |
| programmer | 1.0.0 | **MCP (stdio)** `cubeprog` + skills | OK (tested) |
| sidekick-kb | 1.0.0 | **MCP (HTTP, remote ST)** + skill | Endpoint reachable |
| errata-hunter | 1.0.0 | **MCP (HTTP, remote ST)** + skill | Endpoint reachable |
| debug-dap | 1.1.1 | **MCP (HTTP, local `debugmcp`)** + skills | **Blocked**: needs VS Code extension `ozzafar.debugmcpextension` |

## Reproducing this environment

Prerequisites: VS Code with **STM32CubeIDE for VS Code** (provides `cube`), Git, Python ≥ 3.10, Claude Code.

```powershell
# 1. Confirm the cube CLI and the agentic-ai installer
cube --version
cube agentic-ai --version
cube agentic-ai list-supported-targets

# 2. Preview, then run, the official setup for Claude Code + VS Code (this folder only)
cube agentic-ai setup --project-folder "C:\Projects\stm32\nucleo_g5_claude" --agentic-system claude-code --ide vscode --python venv --dry-run
cube --with 1.1.1 agentic-ai setup --project-folder "C:\Projects\stm32\nucleo_g5_claude" --agentic-system claude-code --ide vscode --python venv

# 3. Diagnose (official installation diagnostic)
cube agentic-ai doctor "C:\Projects\stm32\nucleo_g5_claude" --vscode-profile Default

# 4. Optional, for DAP debug only (third-party extension; requires approval)
code --install-extension ozzafar.debugmcpextension
cube agentic-ai doctor "C:\Projects\stm32\nucleo_g5_claude" --vscode-profile Default

# 5. Restart Claude Code in this folder and approve the project MCP servers in .mcp.json
```

Notes:
- `setup` refuses an already-deployed folder (`SETUP_PROJECT_ALREADY_DEPLOYED`). On a clone of this repository use
  `cube agentic-ai project-deploy-installed . --agentic-system claude-code --ide vscode` (or `project-deploy`) then `doctor . --fix`.
- Licenses accepted by the setup (2026-11-29, with user approval): ST SLA0044 Rev 6, SLA0048 Rev 6 (+ third-party content), BSD-2-Clause, BSD-3-Clause, MIT.
- `cube agentic-ai machine-discovery` writes `machine-catalog.json` into the current directory; it is git-ignored.

## Quick validation commands

```powershell
cube cube-agentic-ai-st-docs search --rpn STM32G564RE
cube cube-agentic-ai-esw --run-with-feedback -- cube cube-agentic-ai-esw --hal-lookup reference --target G5 --peripheral GPIO --layer hal --kind function --symbol HAL_GPIO_TogglePin
cube cube-agentic-ai-esw --examples-query --series STM32G5 --search CDC --max-results 10
cube cube-agentic-ai-mx2-skill --resolve-board "NUCLEO-G564RE"
cube --with 1.2.0 mx pack-manager list-packs
```

Board access: use the `cubeprog` MCP tools (`list_stm32_devices`, `get_cli_version`) from Claude Code.

## Recommended next steps

See the end of [docs/environment-validation-2026-11-29.md](docs/environment-validation-2026-11-29.md#recommended-next-steps).
