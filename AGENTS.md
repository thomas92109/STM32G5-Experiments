# AGENTS.md: Development rules for this project

These rules apply to every human and AI agent working in this repository.
They are **mandatory**. When a rule conflicts with a convenience, the rule wins;
when a rule blocks progress, stop and explain instead of working around it.

Target: **NUCLEO-G564RE** (board MB2067, STM32G564RET3, Cortex-M33 + FPU,
512 KB flash, 112 KB SRAM), confirmed by ST-LINK board name and device ID `0x44A` (Rev A).

Stack: STM32CubeMX2 1.2.0 · HAL2 (`stm32g5xx_hal_drivers` 2.0.0) · FreeRTOS 11.3.1
(pack 2.2.0) · USBX 6.5.1 (pack 2.2.0) on FreeRTOS · USB FS device CDC ACM ·
CMake + Arm GCC 14.3.1 (ST bundles) · VS Code.

Project: `nucleo_g564re.ioc2` at the workspace root; CMake/GCC output generated next to it.
Configuration details: [docs/baseline-configuration.md](docs/baseline-configuration.md).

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

5. **Regenerate** firmware after any hardware or middleware configuration
   change, then build, then review `git diff` before committing.
6. Regenerate only with `pwsh tools/regenerate.ps1` (CMake, targets
   `.debug_GCC+NUCLEO-G564RE` and `.release_GCC+NUCLEO-G564RE`, destination =
   workspace root, `--diff overwrite_with_backup`, then the approved
   post-generation patches). A failing patch step stops the workflow; never build
   or commit after it. CubeMX2 keeps replaced files as `*_bckp` (git-ignored); do
   not delete them unless the user asks.
7. After enabling or reconfiguring middleware, run
   `cube --with 1.2.0 mx composer resolve-dependencies` and save.

## 2. Generated vs. user-owned code

CubeMX2 records ownership of every exported file in
`.settings/exported-files.json` (`fileGroup`):

| fileGroup      | In this project                                                       | Who edits it |
|----------------|-----------------------------------------------------------------------|--------------|
| `generated`    | `generated/**`, `cmake/*.cmake`, `CMakePresets.json`                  | CubeMX2 only. **Never edit by hand.** |
| `pack`         | `stm32g5xx_drivers/**`, `stm32g5xx_dfp/**`, `arch/**`, `middleware/**`, `utilities/**`, `misc/**` | **Never edit** (vendor sources). |
| `project_file` | top-level and per-folder `CMakeLists.txt`                             | Top-level only, inside the documented stub sections (`# Add additional ... here`). |
| `RTE`          | `user_modifiable/**` (startup, linker script, `system_stm32g5xx.c`, RTE headers) | Only when required, documented in `docs/MANUAL_STEPS.md`. |
| `user_code`    | `main.c`, `main.h`                                                    | User-owned, kept minimal: call into `app/` modules. |

Rules:

- Do **not** manually modify CubeMX2-generated initialization files (clock,
  peripheral, interrupt, DMA and middleware configuration code).
- Do **not** modify HAL2, LL, CMSIS, FreeRTOS or USBX vendor sources to work
  around application problems. Fix the configuration or the application instead.

### Approved generated-code exceptions

CubeMX2 remains the authoritative source for hardware configuration, peripheral
initialization, clocks, interrupts, DMA and supported middleware settings. Minimal
modifications of **generated application callbacks, integration stubs and USB packet
memory (PMA) configuration** are permitted only when CubeMX2 provides no official
user-owned extension mechanism (weak function, user hook, CMake stub, CubeMX2 setting)
and only under these conditions (approved 2026-11-30, extended to PMA 2026-12-03):

- A patched callback only **forwards** the call to a user-owned function in
  `app/`; all substantive logic stays in `app/`. A PMA patch changes only
  `HAL_PCD_PMAConfig()` arguments, and only when the CubeMX2 PMA table cannot
  express a non-overlapping layout.
- Never patch vendor HAL, CMSIS, FreeRTOS or USBX sources.
- Every patch is applied by `tools/apply_generated_patches.py`: deterministic,
  version-controlled and idempotent, with the SHA-256 of the pristine generated
  file and of the patched result pinned. Unexpected generated content makes it
  fail visibly (exit 2); then review the new file and re-baseline the patch
  (`--show-hashes`) or remove it.
- The patch step is part of `tools/regenerate.ps1`; regeneration + patch + build
  must reproduce the committed firmware (verified: bit-identical ELF).
- Each patch is documented in `docs/MANUAL_STEPS.md` with its reason; remove it
  when a future CubeMX2 version provides an official extension mechanism.

Approved patches:

| Patch id | File | Change | Status |
|---|---|---|---|
| `freertos-stack-overflow-forward` | `generated/middleware/mx_freertos_app.c` | `#include "app_rtos_hooks.h"`; body of the generated non-weak `vApplicationStackOverflowHook()` → `app_stack_overflow_hook(xTask, pcTaskName)` | Approved by the user 2026-12-03 (CubeMX2 FreeRTOS `check_for_stack_overflow` = 2 always generates the hook as an infinite loop) |
| `usb-log-cdc-forward` | `generated/middleware/mx_usbx_device_cdc_acm.c` | forwarded `usbd_cdc_acm_activate/deactivate()` to `app/` | Approved 2026-11-30, **retired 2026-12-03** (superseded by the app-owned USBX device initialization below; the generated file is pristine again) |

#### App-owned USBX device initialization (approved 2026-12-03)

CubeMX2 1.2.0 generates exactly one CDC ACM class instance. The firmware exposes two
(debug log port + data port), so the USBX **device** initialization is user-owned:

- CubeMX2 USBX `core/applicative/usbx_device_generate_init_code` = `false`. The generated
  `app_usbx_init()` / `app_usbx_device_init()` and the generated CDC ACM callbacks are
  **not called** (`--gc-sections` removes them); never call them in addition.
- `app/Src/usb_device.c` performs, in the generated order: `ux_system_initialize()`
  (pool size `APP_DEFAULT_STACK_SIZE` from CubeMX2), descriptor registration of both
  CDC ACM functions with the ST descriptor library (public
  `usb_device_descriptor_register_class()`), `ux_device_stack_initialize()`, two
  `ux_device_stack_class_register()` calls with one callback set per port, and
  `ux_dcd_stm32_initialize()` from a start task once the scheduler runs.
- CubeMX2 still owns: the USB peripheral (`USB_DRD_FS.DEVICE`, including the **PMA
  table**), all USBX settings (`ux_user.h`, pool size, request buffer length) and the
  first CDC ACM function's endpoints. The second function's endpoint addresses are
  defined in `app/Inc/usb_device.h` and must match CubeMX2 `pma_settings` entries 6..8.
- **PMA layout rule:** no endpoint buffer may overlap the buffer descriptor table
  (8 bytes per endpoint number, PMA 0x00–0x3F for EP0..EP7) or another buffer. CubeMX2
  computes buffer addresses from a fixed base 0x20, so `pma_settings[0]` is a 32-byte
  reservation (EP7 OUT, never opened) and every real buffer starts at 0x40 or above.
  `usb_device_init()` verifies the generated layout at start-up (start-up fails visibly
  otherwise) and `tools/apply_generated_patches.py` checks the reservation after every
  regeneration (`pma-bdt-reservation`).
- Documented in `docs/MANUAL_STEPS.md` and `docs/baseline-configuration.md` §14.

#### App-owned USB string framework (approved 2026-12-07)

The ST descriptor library takes the serial number from a compile-time macro and CubeMX2
1.2.0 has no interface-string setting, so the USBX **string framework** is user-owned
(part of the app-owned device initialization above; no generated or vendor file changes):

- `app/Src/usb_identity.c` builds it once (`usb_identity_init()`, called by
  `usb_device_init()`) and `app/Src/usb_device.c` passes it to
  `ux_device_stack_initialize()` instead of the library's framework, also on every USBX
  subsystem recovery. The library still builds the device and configuration descriptors.
- **Serial number** (index 3) = full 96-bit MCU UID from `HAL_GetDeviceUniqueID()`,
  24 uppercase hex digits; CubeMX2 `usbd_serial_number` is a 24-zero placeholder only.
- **Interface strings** (index 4 onwards, one per function) are defined in
  `app/Inc/usb_identity.h` and set through `i_interface` of the interface handles.
- **VID, PID, manufacturer, product and language ID stay CubeMX2 settings** (USBX
  `device_descriptor_config`); the framework uses only the generated macros. Never
  hard-code them in `app/`.
- **Manufacturer string default: `Spectral Labs`** for every project of this family.
  The **product string is chosen per project** (here `STM32G5 Telemetry`), also in CubeMX2.
- VID/PID 0x1209:0x0001 (pid.codes test PID) is approved for private in-house development
  only (2026-12-07; KNOWN_ISSUES #13). Replace it before any device leaves the lab.
- Standard, porting checklist and host verification (`tools/usb_ports.py`):
  `docs/usb-device-identity.md`.

DTR changes need no patch: each TX task reads them through the public
`UX_SLAVE_CLASS_CDC_ACM_IOCTL_GET_LINE_STATE`.
- Put all custom application code in **separate user-owned files** under
  `app/Inc` and `app/Src`, added through the `target_sources` /
  `target_include_directories` stubs of the top-level `CMakeLists.txt`, or a
  user CMake file included from there.
- Use the documented user hooks instead of editing generated code, for example
  the weak `pre_system_init_hook()` / `post_system_init_hook()` of
  `generated/hal/mx_system.c`, implemented in a user file.
- Before editing any file inside the project, check its `fileGroup` in
  `.settings/exported-files.json`.
- Regeneration safety is verified: an unchanged regeneration produces no Git
  difference and a bit-identical ELF. Any diff in `user_code`/`app/` files after
  regeneration is a defect to investigate.

## 3. APIs and evidence

- Use **HAL2** APIs, not legacy HAL1 APIs. LL from the same HAL2 driver pack is
  acceptable where HAL2 has no equivalent or for a documented performance reason.
- Before using an API, confirm it in **this order**: installed headers in this
  project; the ST eSW context (`cube cube-agentic-ai-esw --hal-lookup ...`);
  official ST documentation (`cube cube-agentic-ai-st-docs ...`); official STM32G5
  examples (eSW examples explorer / STM32CubeG5). **Do not invent API calls.**
- Reference examples for this board (STM32CubeG5 commit `55256c5`):
  - `example_usbx_device_cdc_acm_uart_freertos` (eSW id 13242) for USBX/FreeRTOS/CDC ACM,
  - `example_template_start_from_nucleo` (eSW id 13240) for LED/button/console wiring.
- When reporting facts, **state the source**: STM32 agent integration (name the
  context and whether it was a native MCP call, a skill or a CLI call), installed
  headers/sources, or general web search / model knowledge. Label unverified
  knowledge as such.

## 4. When CubeMX2 cannot do it

If CubeMX2 cannot generate a required configuration:

1. Explain the limitation, with the command and output that show it.
2. Propose a maintainable solution (user-owned file, documented hook, CMake
   stub) **before** implementing any workaround.
3. Record the approved manual step in `docs/MANUAL_STEPS.md` (what, why, where,
   how to reapply after regeneration).

Known limitations: see [docs/baseline-configuration.md](docs/baseline-configuration.md#known-limitations-and-open-issues)
(CRS synchronization is not started by generated code; USB errata 2.18.1 margin unverified).

## 5. Target access: explicit authorization required

**Never connect to, reset, halt, debug, read, erase or program the target MCU
without explicit user authorization in the current session.**

- This covers every cubeprog MCP tool that opens a target connection
  (`read_stm32_memory`, `program_stm32*`, `erase_stm32`, `read_option_bytes`,
  `write_option_bytes`, `lock_chip`), every DebugMCP debug session
  (`start_debugging`, `restart_debugging`, `pause_execution`, …) and any
  `STM32_Programmer_CLI` / GDB server invocation.
- Probe enumeration without a target connection (`list_stm32_devices`,
  `get_cli_version`) is allowed.
- Treat **any** target connection as a reset: cubeprog `read_stm32_memory`
  connects in *Normal mode with software reset* even when `mode: HOTPLUG` is
  passed (connector 1.0.0 / Programmer 2.24.0).

- Use the cubeprog MCP server for programming and inspection, never
  `STM32_Programmer_CLI` directly. Only one owner of the ST-LINK at a time: no
  flashing while a debug session is active.

## 6. Safety: never without explicit authorization

- Do **not** alter option bytes, TrustZone/security settings, RDP/protection
  levels, or run `lock_chip` / `write_option_bytes` / `erase_stm32`.
  (Errata ES0656 2.2.10: never clear `WWDG_SW`.)
- Do **not** push to any remote repository.
- Do **not** install software, packs or extensions, or accept licenses, without
  user approval.

## 7. Build

- Build only with ST's bundles through `cube cmake` (4.4.3), which drives Ninja
  1.13.2 and GCC 14.3.1, or through the `cube-agentic-ai-build` context. Tool
  versions are pinned in the project lock `.settings/bundles.store.json`; keep GCC
  at the version CubeMX2 generates for (`CMakePresets.json` → `GCC.14.3.1.cmake`). Never
  use the `cmake` first on `PATH` (Nordic NCS CMake 3.21; CubeMX2 projects need
  ≥ 3.30), nor `ninja`/`arm-none-eabi-*` directly.
- Follow ST's build security policy: workspace trust before the first
  configure; never weaken warnings, diagnostics or verification to pass a build.
- The baseline builds with **0 warnings**. Keep it that way.

## 8. Version control

- Local Git tracks every configuration change; commit the `.ioc2` and its
  regenerated output together, with a message stating the configuration change.
- `.gitattributes` disables line-ending conversion so regenerated files compare
  byte-for-byte.
- Never commit build outputs (`build/`), `*_bckp`, virtual environments or secrets.

## 9. Firmware architecture: DMA and asynchronous I/O (permanent)

These requirements apply to this project and to every future peripheral experiment.

### 9.1 General principles

- Prefer hardware offloading, DMA and asynchronous peripheral operation wherever
  supported and appropriate.
- Avoid blocking HAL peripheral functions and busy-wait polling loops during
  normal operation. Use interrupt-driven communication when DMA is unavailable or
  gives no meaningful advantage.
- Blocking operations during initialization are acceptable when necessary and
  bounded by a timeout.
- FreeRTOS blocking primitives (queues, semaphores, task notifications, task
  delays) are encouraged; they let other tasks run. Do not add software polling
  tasks.
- Keep ISRs short, deterministic and non-blocking. Use hardware timers for precise
  timing rather than software delays.
- **Blocking a FreeRTOS task using scheduler-aware synchronization primitives is
  acceptable. Busy-waiting or blocking the execution of unrelated tasks is not. DMA
  remains the preferred mechanism for hardware-supported data transfers.**
  - *Blocking a task* (queue/semaphore/mutex/notification wait, `vTaskDelay`,
    a middleware call that waits on such a primitive) suspends only that task;
    the scheduler keeps the CPU available to every other ready task. Allowed when
    the wait is bounded or the task is dedicated to it (e.g. the USB TX task).
  - *Blocking the CPU* (busy-wait loops, `HAL_Delay()` after the scheduler has
    started, long critical sections, interrupts masked for long, long ISRs)
    stops unrelated tasks. Not allowed during normal operation; the only accepted
    exceptions are bounded hardware-mandated delays inside vendor drivers and the
    terminal start-up error path before the scheduler runs.

### 9.2 DMA configuration

- Configure DMA channels, request sources, priorities, interrupts and modes
  through CubeMX2 wherever supported (per-peripheral `system/dma/...` parameters).
- Consult the official STM32G5 HAL2 documentation and examples before
  implementing a DMA operation.
- Circular DMA for continuous acquisition; normal DMA for finite transfers;
  evaluate linked-list DMA where it gives a real benefit.
- Use correct buffer alignment and placement; verify that buffers are in
  DMA-accessible memory; never modify or reuse a buffer while its transfer is active.
- Handle DMA errors, timeouts, aborts and recovery. Avoid unnecessary copies.

### 9.3 UART (future)

- Circular RX DMA with Receive-to-Idle or the programmable receiver timeout.
- TX through DMA with queued or otherwise asynchronous transmission.
- Enable hardware FIFOs where appropriate; handle framing errors, overruns and recovery.
- Never use blocking UART transmission for debug logging.
- The ST-LINK VCP is wired to **PA2/PA3** (board labels `DBG_VCP_TX/RX`); both
  USART2 (AF7) and LPUART1 can drive these pins. Do not enable a UART until a
  phase asks for one.

### 9.4 ADC (future)

- Hardware-timer-triggered acquisition for deterministic sampling; DMA to memory;
  circular DMA for continuous sampling; process on half/complete events or an
  equivalent double buffer.
- No per-conversion polling and no per-sample CPU interrupt at high rates.
- Processing must not silently fall behind acquisition: detect and report buffer
  overruns and missed samples.

### 9.5 USBX CDC ACM and debug logging

Verified USB architecture (installed HAL2 2.0.0 sources):

- USB_DRD_FS has **no DMA**: `USB_DRD_GetDmaStatus()` always returns
  `USB_CORE_CONFIG_DISABLED`, and no GPDMA request exists for USB. Packet data is
  copied by the CPU between SRAM and the dedicated USB packet memory (PMA) in the
  USB ISR (`USB_DRD_ReadPMA()` / `USB_DRD_WritePMA()`), at most 64 bytes per FS packet.
- Do not assume or configure GPDMA for USB.

Verified write path (USBX 6.5.1 FreeRTOS port): `ux_device_class_cdc_acm_write()`
→ class mutex (`xSemaphoreTakeRecursive`) → `_ux_device_stack_transfer_request()`
→ `_ux_dcd_stm32_transfer_request()` → `HAL_PCD_SetEndpointTransmit()` (arms the
endpoint, returns) → `xSemaphoreTake(…, timeout)`; completion in the USB ISR via
`HAL_PCD_DataInStageCallback()` → `xSemaphoreGiveFromISR()` + `portYIELD_FROM_ISR()`.
The caller is suspended by the scheduler; no busy-wait, only short bounded critical
sections. Details: [docs/usb-transmission-architecture.md](docs/usb-transmission-architecture.md).

Pitfalls of the installed stack (must be handled by the logging design):

- Device bulk endpoints default to `UX_WAIT_FOREVER`; `UX_NON_CONTROL_TRANSFER_TIMEOUT`
  is not applied on the device side. Set the write timeout with
  `UX_SLAVE_CLASS_CDC_ACM_IOCTL_SET_WRITE_TIMEOUT` (value in FreeRTOS ticks).
- The FreeRTOS port's `UX_PERIODIC_RATE` must equal `configTICK_RATE_HZ`
  (configured: USBX `ux_periodic_rate` = 1000; enforced by `_Static_assert` in
  `app/Src/usb_log.c`).
- After a write timeout the IN transfer stays armed and USBX later signals the
  transfer semaphore with no waiter (completion or `IOCTL_ABORT_PIPE`); the
  semaphores live for the whole stack lifetime, so neither abort nor reconnection
  resynchronizes the endpoint (upstream eclipse-threadx/usbx#165, unfixed).
  **Policy: a write timeout latches a fault on that port** (temporary workaround,
  [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md)). Transfer semaphores are per endpoint and
  the write mutex per CDC ACM instance, so the other port keeps working. When **every**
  port has latched its fault, `app/Src/usb_device.c` restarts the complete USBX device
  subsystem (public USBX/ST DCD API only, USB interrupt masked, 500 ms detach, bounded
  retries) and clears the faults; a single latched port stays latched until then or
  until MCU reset. Never call USBX from a TX task whose port fault is latched.
- A host-halted IN endpoint makes the writer loop on `vTaskDelay(100 ms)` with no
  timeout; only the dedicated TX task may ever call the write API.
- `ux_device_class_cdc_acm_write()` checks the device state before dereferencing
  the endpoint; a disconnect ISR in between is a known race (KNOWN_ISSUES.md).
- Formatting: newlib-nano `vsnprintf()` into a caller-local buffer, serialized by a
  FreeRTOS mutex (`configUSE_NEWLIB_REENTRANT = 0`). Float conversions (`%f %e %g`)
  are linked (`-u _printf_float`) and allocate from the **newlib heap** through
  `_dtoa_r` (linker `HEAP_SIZE` = 4 KiB; exhaustion asserts inside newlib).
- Use newlib `malloc` and stdio formatting **only through `usb_log`** (or under the
  same mutex); the newlib allocator and reentrancy state are shared and unlocked.
  Application allocations use FreeRTOS (static objects or heap_4), never `malloc`.

Rules:

- Use only the official USBX and HAL2 transfer mechanisms. Do not use the
  callback-based CDC ACM transmission API in this project (keep
  `UX_DEVICE_CLASS_CDC_ACM_TRANSMISSION_DISABLE`).
- Application logging is asynchronous: producers submit into a **bounded** FreeRTOS
  message queue **without waiting** (`xQueueSend(…, 0)`), using fixed-size
  messages (no per-message dynamic allocation); a **dedicated, low-priority USB TX
  task** blocks indefinitely on the empty queue and is the only caller of
  `ux_device_class_cdc_acm_write()` for its port.
- Two CDC ACM ports (`usb_log_port_t`: debug, data) are fully independent: own queue,
  TX task, CDC instance pointer, DTR gate, counters and latched fault. Only the newlib
  formatting mutex is shared. A stalled or faulted port must not affect the other.
- Every USB transfer has a finite timeout (target **100 ms**). Handle partial
  transfers, timeouts, disconnection and reconnection.
- A stalled, disconnected or slow host must never block unrelated tasks. Drop
  messages safely when the queue is full or USB is not ready, and maintain
  dropped-message, transfer-error and timeout counters.
- Never format (`printf`) or transmit over USB inside an ISR.
- Hardware test requirement: deliberately stall USB communication (host stops
  reading / port closed / cable removed) and verify that the heartbeat and other
  application tasks keep their intended rates. With two ports, also stall one port
  and verify that the other keeps transmitting.

### 9.6 FreeRTOS interrupt priorities

- Verify every NVIC priority against `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY`
  (= 5). An ISR that calls a FreeRTOS `...FromISR` API, directly or through
  middleware (USBX), must have priority **≥ 5** (numerically).
- Keep high-priority time-critical ISRs (0–4) free of FreeRTOS calls.
- Document every interrupt priority and its purpose in
  [docs/baseline-configuration.md](docs/baseline-configuration.md#interrupt-priorities).

### 9.7 Resource accounting for every new peripheral

Document: transfer mechanism (DMA / interrupt / polling); DMA channel and request
allocation; buffer sizes and SRAM use; interrupt priorities; completion
notification; error handling and recovery; any remaining blocking operation and
why it is needed. Do not enable unnecessary peripherals or reserve DMA channels
for hypothetical future experiments.

## 10. STM32Cube for Agentic AI integration

- For any STM32 / STM32Cube request, invoke the `cube-agentic-ai-routing` skill
  before planning, and use the services it selects (including its user journey).
- Files under `.claude/skills/cube-agentic-ai-*`, `.claude/rules/cube-agentic-ai-*`,
  `.cube-ai/`, `.mcp.json` and `.settings/bundles*.store.json` are deployed or
  maintained by ST's tooling. Do not hand-edit them; manage them with
  `cube agentic-ai project-add | project-remove | doctor`.
- DebugMCP (`ozzafar.debugmcpextension` 2.4.4, MIT, Microsoft) exposes an
  **unauthenticated** loopback HTTP endpoint (`localhost:3001`) with
  `evaluate_expression` / `start_debugging`. Never change its `debugmcp.bindHost`
  away from loopback. Its debug tools are target access (section 5).
