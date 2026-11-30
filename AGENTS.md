# AGENTS.md: Development rules for this project

These rules apply to every human and AI agent working in this repository.
They are **mandatory**. When a rule conflicts with a convenience, the rule wins;
when a rule blocks progress, stop and explain instead of working around it.

Target: **NUCLEO-G564RE** (STM32G564RET3, Cortex-M33, 512 KB flash),
confirmed on 2026-11-29 by ST-LINK board name and device ID `0x44A`.

Planned stack: STM32CubeMX2 · HAL2 · FreeRTOS · USBX on FreeRTOS ·
USB FS device CDC ACM (virtual COM port) · CMake + Arm GCC · VS Code.

---

## 1. Configuration authority (STM32CubeMX2)

1. **STM32CubeMX2 is the authoritative source** for hardware (pins, clocks,
   peripherals, NVIC, DMA) and middleware (FreeRTOS, USBX) configuration.
2. The `.ioc2` file **must stay synchronized** with the generated firmware.
   Every commit that changes the `.ioc2` also contains the matching regenerated
   output, and vice versa.
3. Modify and validate the project with the **official CubeMX2 CLI**, headless:
   - Direct calls: `cube --with 1.2.0 mx <command> ...` (version pinned).
   - Connector calls: `cube cube-agentic-ai-mx2-skill ...`.
   - Never launch the MX2 GUI from an agent, never pass `--port`, never run
     `mx shutdown`.
4. **Never read, parse or edit an `.ioc2` file directly.** The only permitted
   access is the read-only-flag test defined by ST's
   `cube-agentic-ai-mx2-ioc2-guard` rule.
5. **Regenerate** firmware after any hardware or middleware configuration
   change, then build, then review `git diff` before committing.
6. Generation goes to an explicit destination agreed with the user; record it in
   `README.md`.

## 2. Generated vs. user-owned code

CubeMX2 records ownership of every exported file in
`<project>/.settings/exported-files.json` (`fileGroup`):

| fileGroup      | Examples                                                 | Who edits it |
|----------------|----------------------------------------------------------|--------------|
| `generated`    | `generated/**`, `cmake/*.cmake`, `CMakePresets.json`     | CubeMX2 only. **Never edit by hand.** |
| `pack`         | `stm32g5xx_drivers/**`, `stm32g5xx_dfp/**`, `arch/cmsis/**`, middleware packs | **Never edit** (vendor sources). |
| `project_file` | top-level and per-folder `CMakeLists.txt`                | Only inside the documented stub sections (`# Add additional ... here`). |
| `RTE`          | `user_modifiable/**` (startup, linker script, system file) | Edit only when required, and document why. |
| `user_code`    | `main.c`, `main.h`                                       | User-owned, but keep changes minimal (call into app modules). |

Rules:

- Do **not** manually modify CubeMX2-generated initialization files.
- Do **not** modify HAL2, LL, CMSIS, FreeRTOS or USBX vendor sources to work
  around application problems. Fix the configuration or the application instead.
- Put all custom application code in **separate user-owned source and header
  files** (planned location: `app/` with `app/Inc` and `app/Src`), added to the
  build through the `target_sources` / `target_include_directories` stubs in the
  top-level `CMakeLists.txt`, or a user CMake file included from there.
- Follow the CubeMX2-generated project structure and its documented
  user-modifiable files and build integration mechanisms. Do not restructure it.
- Before editing any file inside a generated project, check its `fileGroup` in
  `.settings/exported-files.json`.

## 3. APIs and evidence

- Use **HAL2** APIs (`stm32g5xx_hal_drivers` 2.x), not legacy HAL1 APIs.
  LL from the same HAL2 driver pack is acceptable where HAL2 has no equivalent
  or for a documented performance reason.
- Before using an API, confirm it in **this order**: installed headers in the
  generated project; then the ST eSW context (`cube cube-agentic-ai-esw
  --hal-lookup ...`); then official ST documentation (`cube
  cube-agentic-ai-st-docs ...`); then official STM32G5 examples (eSW examples
  explorer / STM32CubeG5). **Do not invent API calls.**
- Reference example for this project's target stack:
  `example_usbx_device_cdc_acm_uart_freertos` (eSW id 13242, NUCLEO-G564RE,
  `STMicroelectronics/STM32CubeG5/examples/middleware/usbx/device_cdc_acm_uart_freertos`).
- When reporting facts, **state the source**: STM32 agent integration (name the
  context), installed headers, or general web search / model knowledge. Label
  unverified knowledge as such.

## 4. When CubeMX2 cannot do it

If CubeMX2 cannot generate a required configuration:

1. Explain the limitation, with the command and output that show it.
2. Propose a maintainable solution (user-owned file, documented hook, CMake
   stub) **before** implementing any workaround.
3. Record the approved manual step in `docs/MANUAL_STEPS.md` (what, why, where,
   how to reapply after regeneration).

## 5. Build, flash and debug

- Build with ST's bundled tools: `cube cmake` (4.0.1) and `cube ninja` (1.13.1),
  or through the `cube-agentic-ai-build` context.
  **Do not** use the `cmake` first on `PATH`: it is a Nordic NCS CMake 3.21, and
  CubeMX2 projects require CMake ≥ 3.30.
- Program and inspect the board only through the **cubeprog MCP server**
  (`cube-agentic-ai-programmer` context), not by calling
  `STM32_Programmer_CLI` directly.
- Programming a new or changed image needs explicit user approval naming the
  image path and its SHA-256.
- Note: the cubeprog `read_stm32_memory` tool connects in **Normal mode with
  software reset** even when `mode: HOTPLUG` is passed (observed with connector
  1.0.0 / Programmer 2.24.0). Treat any target connection as resetting the MCU.

## 6. Safety: never without explicit authorization

- Do **not** alter option bytes, TrustZone/security settings, RDP/protection
  levels, or run `lock_chip` / `write_option_bytes` / `erase_stm32`.
- Do **not** push to any remote repository.
- Do **not** install software, packs or extensions, or accept licenses, without
  user approval.

## 7. Version control

- Local Git tracks every configuration change.
- Commit the `.ioc2` and its regenerated output together, with a message that
  states the configuration change.
- **Regeneration-safety check:** after regenerating without configuration
  changes, `git status` must show no changes to user-owned files. Any diff in
  `user_code`/`app/` files after regeneration is a defect to investigate.
- `.gitattributes` disables line-ending conversion so regenerated files compare
  byte-for-byte.
- Never commit build outputs, virtual environments or secrets.

## 8. STM32Cube for Agentic AI integration

- For any STM32 / STM32Cube request, invoke the `cube-agentic-ai-routing` skill
  before planning, and use the services it selects.
- Files under `.claude/skills/cube-agentic-ai-*`, `.claude/rules/cube-agentic-ai-*`,
  `.cube-ai/`, `.mcp.json` and `.settings/bundles*.store.json` are deployed by
  ST's installer. Do not hand-edit them; manage them with
  `cube agentic-ai project-add | project-remove | doctor`.
