# Environment validation: 2026-11-29

Host: Windows 11 Pro (10.0.26300), PowerShell 7, Claude Code 2.1.318.
Board: NUCLEO-G564RE, ST-LINK SN `0048004C3335511233363834`.

**Source legend.** Each result is tagged with where it came from:
- **[ST-agent]**: the STM32Cube for Agentic AI integration (connector CLI or MCP server).
- **[ST-tool]**: an official ST tool used directly (`cube`, CubeMX2, CubeProgrammer), not via an agent connector.
- **[local]**: OS / filesystem inspection.
- **[web]**: general web search. *None used:* the fetch of
  `https://dev.st.com/stm32cube-agentic-ai/stm32cube-agentic-ai-start/index.html`
  timed out twice. The installer's bundled manual (`cube agentic-ai get-user-manual`)
  and `--help` output were used as the official reference instead.

---

## 1. Official installation diagnostic [ST-agent]

```
cube agentic-ai setup --project-folder "C:\Projects\stm32\nucleo_g5_claude" --agentic-system claude-code --ide vscode --python venv
```
Result: `ok: true`, `status: ALL_DEPLOYED`, `readiness: CHECK_MANUALLY`, 10 bundles
(1 already installed, 9 newly installed), no blocked services at setup time; beta notice.

```
cube agentic-ai doctor "C:\Projects\stm32\nucleo_g5_claude" --vscode-profile Default
```
Result: `ok: true`, **`readiness: ACTION_REQUIRED`**

| Context | Requirement | Status |
|---|---|---|
| build | stm32cube-vscode-extension | satisfied |
| debug-dap | stm32cube-vscode-extension | satisfied |
| debug-dap | **debugmcp-extension** (`ozzafar.debugmcpextension`) | **unmet**: blocks services S1–S4 |
| debug-dap | cube-cmsis-scanner | satisfied |
| esw | python ≥ 3.10 | satisfied |
| mx2-skill | stm32cubemx-application 1.2.0 | satisfied |

Doctor states it checks *installation only*: extension activation and AI/MCP tool
availability are not checked. Those were tested separately below.

## 2–3. Available services and their mechanism [ST-agent]

| Service (routing catalog) | Mechanism | Endpoint / command | Probe result |
|---|---|---|---|
| cli.project-housekeeping, cli.doctor | Skill → local CLI | `cube agentic-ai ...` | OK |
| stm32cubecli.cube | Skill → local CLI | `cube ...` | OK |
| mx2.create-or-configure-project, mx2.generate-export | Skill + rule → local CLI | `cube cube-agentic-ai-mx2-skill`, `cube --with 1.2.0 mx` | OK |
| esw.examples-explorer, esw.hal-ll-guidance (×3), esw.application-code, esw.environment-setup | Skill → local CLI (Python) | `cube cube-agentic-ai-esw` | OK |
| st-docs.source-discovery, document-topology, raw-asset-retrieval | Skill → local CLI | `cube cube-agentic-ai-st-docs` | OK |
| build.environment-setup, build.build-launch | Skill → local CLI | `cube cmake` / `cube ninja` | Not testable until a project is generated |
| cubeprog.* (flash, inspect, erase, option-bytes, security-lock, docs) | **MCP stdio** | `cube cube-agentic-ai-prog --stdio` | `initialize` OK; 11 tools: `search_knowledge_base, program_stm32, program_stm32_external_flash, list_stm32_devices, get_cli_version, read_stm32_memory, erase_stm32, read_option_bytes, write_option_bytes, list_option_byte_definitions, lock_chip` |
| sidekick-kb.knowledge-search | **MCP HTTP (remote ST)** | `https://stm32-sidekick.mcp.st.com/mcp/` | `initialize` OK (`client-app-mcp-server` 1.0.0); tools `kb_query, kb_get_tags` |
| errata-hunter.errata-lookup | **MCP HTTP (remote ST)** | `https://stm32-errata-hunter.mcp.st.com/mcp/` | `initialize` OK (`stm32-errata-hunter-mcp` 1.0.1); tool `retrieve_errata_by_list_peripheral` |
| dap-debug.* (4 services) | Skills + **MCP HTTP (local)** | `http://localhost:3001/mcp` | **Connection refused**: served by the missing DebugMCP VS Code extension |

**Claude Code session caveat.** `.mcp.json` was created during this session, so its
servers are not loaded into the running session, and the newly deployed skills are not in
its skill list. The MCP servers were therefore validated at protocol level with a
stdlib MCP client (JSON-RPC `initialize`, `tools/list`, `tools/call`). Skills were
validated by running the exact CLI commands they prescribe. After restarting Claude Code
in this folder and approving the project MCP servers, they become native tools.

## 4. Official documentation context, STM32G564 [ST-agent]

```
cube cube-agentic-ai-st-docs search --rpn STM32G564RE
```
`count: 3` (AN 1, ES 1, DS 1):

| Document | Title | Revision |
|---|---|---|
| DS14920 | Arm Cortex-M33 32-bit MCU + TrustZone + FPU, 280 MHz, up to 512 KB flash, 112 KB RAM, … | Rev 1.1 (lists STM32G564RE) |
| ES0656 | STM32G564xx, STM32G554xx, STM32G563xx, and STM32G553xx device errata | Rev 1 |
| AN4879 | Introduction to USB hardware and PCB guidelines using STM32 MCUs | Rev 13 |

Lookup page: `https://www.st.com/en/microcontrollers-microprocessors/stm32g5-series/documentation.html`

## 5. Embedded software context, HAL2 API and example [ST-agent]

```
cube cube-agentic-ai-esw --run-with-feedback -- cube cube-agentic-ai-esw --hal-lookup reference --target G5 --peripheral GPIO --layer hal --kind function --symbol HAL_GPIO_TogglePin
```
`exit_code 0`, `applicability: available`, `coverage: complete`, docs version 2.0.0:
- Declaration: `void HAL_GPIO_TogglePin(hal_gpio_t gpiox, uint32_t pins)`
- `gpiox`: HAL_GPIOx, selected GPIO port based on `hal_gpio_t`; `pins`: combination of `HAL_GPIO_PIN_x` (x = 0..15)
- Source: `https://dev.st.com/stm32cube-docs/stm32g5xx-hal-drivers/2.0.0/en/docs/drivers/hal_drivers/gpio/api/hal_gpio_exported_functions.html`

(Note the HAL2 signature: a port enum, not the HAL1 `GPIO_TypeDef*` + `uint16_t`.)

```
cube cube-agentic-ai-esw --examples-query --series STM32G5 --search CDC --max-results 10
```
4 matches (G5 boards in catalog: B-G564E-DPOW1, B-G564E-MC1S, NUCLEO-G564RE). Most relevant:
- **id 13242 `example_usbx_device_cdc_acm_uart_freertos`**: NUCLEO-G564RE, PCD, "USBX Device CDC freertos example",
  `https://github.com/STMicroelectronics/STM32CubeG5/tree/main/examples/middleware/usbx/device_cdc_acm_uart_freertos`
- Host variants: 13246 (host CDC ACM FreeRTOS), 13248 (host HID+CDC ACM FreeRTOS), 13247 (host CDC ACM no-OS, B-G564E-DPOW1).

README content was not materialized (`status: not_materialized`). Source has not been retrieved yet.

## 6. CubeMX2 headless [ST-agent] + [ST-tool]

```
cube cube-agentic-ai-mx2-skill --resolve-board "NUCLEO-G564RE"
```
`status: success`, `match: exact`, `selected: NUCLEO-G564RE`, `series: G5`, `compatible: true` (bundled catalog, 420 entries).

```
cube --with 1.2.0 mx --version        → 1.2.0
cube --with 1.2.0 mx pack-manager list-packs
```
Exit 0 in ~3 s, no GUI window, 394 packs listed. Relevant: `freertos 2.2.0`, `usbx 2.2.0`,
`basic_stdio 2.1.0`: **metadata only, compatible**; G5 DFP / HAL2 / board / no-OS templates: installed.
No `stm32cubemx2_templates_*` FreeRTOS pack is listed for G5; the middleware packs are expected
to provide the RTOS integration (verify in the firmware phase with `mx middleware get-available-middleware`).

Not tested: project creation, configuration and generation (excluded from this phase).

## 7. STM32CubeProgrammer access [ST-agent]

cubeprog MCP `get_cli_version` → `C:\Users\thomas\AppData\Local\stm32cube\bundles\programmer\2.24.0+st.1\bin\STM32_Programmer_CLI.exe`, **v2.24.0**.
(Before deployment, [ST-tool] `STM32_Programmer_CLI --version` on PATH → v2.21.0 from CubeCLT 1.20.0.)

## 8. Board detection [ST-agent]

cubeprog MCP `list_stm32_devices` (no target connection): ST-LINK Probe 0, SN
`0048004C3335511233363834`, FW `V3J17M11`, Board `NUCLEO-G564RE`; VCP `COM3` (STLINK-V3); no DFU / J-Link.

cubeprog MCP `read_stm32_memory` `{address: 0x08000000, size: 2, port: "SWD sn=…", mode: "HOTPLUG"}`:
executed `STM32_Programmer_CLI -c port=SWD sn=0048004C3335511233363834 -r32 0x08000000 2`

| Field | Value |
|---|---|
| Voltage | 3.29 V |
| SWD freq | 8000 kHz |
| Connect mode / Reset mode | **Normal / Software reset** |
| Device ID | 0x44A, Rev A, "STM32G55x/56x" |
| NVM | 512 KB; Cortex-M33; BL 0x90; SFSP v1.0.0 |
| `0x08000000` | `200007C8` (existing firmware present: valid initial SP) |

**Finding:** the connector **dropped the `mode` argument**, so the connection used Normal mode
with software reset instead of hot-plug. Nothing was written, erased or changed in option bytes,
but the running application was probably reset when the probe connected. The `size` value
was passed as a byte count (4 bytes returned, not 2 words). Both are connector 1.0.0 behaviours
to keep in mind and report to ST if needed.

---

## Recommended next steps

1. **Restart Claude Code** in this folder and approve the four project MCP servers from `.mcp.json`.
   Check that the `cube-agentic-ai-*` skills and `cubeprog` tools appear natively.
2. **Decide on DebugMCP** (`ozzafar.debugmcpextension`, third-party): install it to enable DAP debug
   through the agent, or keep debugging manual through STM32CubeIDE for VS Code + ST-LINK GDB server.
3. **Firmware phase, configuration** (CubeMX2 CLI only):
   - Decide the project name and location (root conflicts with the reference `NucleoG5_test.ioc2`).
   - `mx project create-from-board` NUCLEO-G564RE → enable FreeRTOS and USBX via
     `mx middleware enable-middleware` (installs `freertos`/`usbx` 2.2.0 packs; approve licenses),
     configure USB FS device + CDC ACM class, the clock (USB needs a 48 MHz source), and LPUART1 VCP for logs.
   - Use example 13242 (`device_cdc_acm_uart_freertos`) as the evidence base via the eSW example source analyst.
4. **Generate** CMake/GCC, commit, **regenerate unchanged**, and confirm a clean `git status` (regeneration-safety baseline).
5. **Build** with `cube cmake` presets (not PATH CMake), then run the build-environment-setup check.
6. Run an **errata check** (errata-hunter, ES0656) for USB, RCC/CRS and LPUART before writing application code.
7. Program only after an explicit approval naming image path + SHA-256.

---

## Update A: native agent integration (second Claude Code session)

After restarting Claude Code in this folder:

| Check | Mechanism | Result |
|---|---|---|
| Skills loaded | Claude Code skill list | 31 `cube-agentic-ai-*` skills; routing skill invoked natively |
| MCP servers loaded | native tools `mcp__<server>__*` | `cubeprog` (11 tools), `stm32-sidekick-kb` (2), `stm32-errata-hunter` (1), `debugmcp` (18, after reconnect) |
| Sidekick: STM32G564 | native MCP `kb_query` (G5 tag) | DS14920 Rev 1: Cortex-M33 + TrustZone + FPU, 280 MHz, up to 512 KB flash with ECC, 112 KB SRAM; DB5942 lists USB 2.0 FS |
| Errata Hunter | native MCP `retrieve_errata_by_list_peripheral` (STM32G564RET3; USB*, LPUART1, RCC, CRS*, System) | ES0656 Rev 1: USB 2.18.1, LPUART 2.15.1, System 2.2.1–2.2.11; none for RCC/CRS |
| eSW example 13242 | skill + CLI (`--examples-files/-readme/-materialize`) | README and sources read (STM32CubeG5 commit `55256c5`) |
| CubeMX2 routing | routing skill → MX2 journey skill → mx2 skill → CLI `--resolve-board` | exact, compatible |
| Doctor | skill + CLI `cube agentic-ai doctor … --vscode-profile Default` | **READY** (10 contexts, nothing blocked) |

The custom Python MCP client from the first session is no longer needed.

## Update B: DebugMCP

- Extension `ozzafar.debugmcpextension` **2.4.4** is installed in the VS Code Default profile.
  It was installed outside the agent sessions on 2026-11-29 23:02 (local time); the agent did not install it.
- Publisher ID `ozzafar`, displayed as "Microsoft DevLabs"; source `github.com/microsoft/DebugMCP`
  (Microsoft organization); **MIT** license (© Microsoft Corporation). [web, marketplace + GitHub]
- Function: an MCP server driving the VS Code debugger, with 18 tools (start/stop/step/continue/pause,
  breakpoints and logpoints, variables, `evaluate_expression`, output capture). Streamable HTTP on
  `http://localhost:3001/mcp`, bound to `127.0.0.1` and `::1` only (verified: `Code.exe` listening on
  both). The endpoint is **unauthenticated**; Host/Origin header checks and secret redaction are
  documented. Activates on VS Code startup. It also installed a `debug-live` skill into
  `~/.agents/skills/` and `~/.copilot/skills/`, outside this project.
- Native call `get_debug_status` → `no-session` (read-only, no target access).
- Without VS Code running, the `debugmcp` MCP server fails to connect (ECONNREFUSED).

## Update C: Phase 2 documentation access

- `cube cube-agentic-ai-st-docs download --doc-id UM3659` and `--doc-id RM0514` timed out (no data
  for 30 s from st.com), four attempts for UM3659 and two for RM0514. With user approval, Sidekick was
  used as the second-choice source: it returned RM0514 (CRS, HSI48), DS14920, DB2196 and AN6363 content,
  but it does not index UM3659.
