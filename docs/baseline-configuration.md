# Baseline configuration: NUCLEO-G564RE · HAL2 · FreeRTOS · USBX CDC ACM

Phase 2 baseline, 2026-11-29. Baseline commit: `632bc69`.
**Phase 3 changes (2026-11-30, `981784c`) are summarized in [§13](#13-phase-3-changes-2026-11-30);
where they differ, §13 supersedes §1–§12.**
Project file: `nucleo_g564re.ioc2` (workspace root). Generated with STM32CubeMX2 1.2.0
(headless CLI), target `.debug_GCC+NUCLEO-G564RE`, format CMake.

Source tags: **[MX2]** CubeMX2 CLI output · **[gen]** generated code in this repo ·
**[src]** installed vendor sources · **[eSW]** ST embedded-software connector (CLI skill) ·
**[MCP-sidekick]** / **[MCP-errata]** native MCP calls · **[docs-cli]** ST docs connector.

---

## 1. Software versions and licenses

| Component | Version | License (as installed) |
|---|---|---|
| STM32CubeMX2 (headless bundle) | 1.2.0 | – |
| `stm32g5xx_hal_drivers` (HAL2/LL) | 2.0.0 | see `stm32g5xx_drivers/LICENSE.md` |
| `stm32g5xx_dfp` | 2.0.0 | see `stm32g5xx_dfp/LICENSE.md` |
| `nucleo-g564re_hw-board` | 2.0.0 | see `misc/…/LICENSE.txt` |
| `freertos` pack → FreeRTOS kernel | 2.2.0 → 11.3.1 | **MIT** (pack `LICENSE.md`: Amazon, Arm, STMicroelectronics) |
| `usbx` pack → USBX | 2.2.0 → 6.5.1 | **MIT** (pack `LICENSE.md`: eclipse-threadx/usbx_STM32, USBX) |
| `syscalls` | 2.0.2 | – |
| GNU Arm GCC (bundle) | 14.3.1+st.2 | – |
| CMake / Ninja (bundles) | 4.0.1+st.3 / 1.13.1+st.1 | – |

The packs were installed with user approval through `mx middleware enable-middleware`
(FreeRTOS, USBX). The installed tool versions are locked per platform in `.settings/bundles-lock.store.json`.

## 2. CubeMX2 configuration (as applied, in order)

All commands are `cube --with 1.2.0 mx …`, each phase ending with `project save`.

| Step | Command(s) / parameter path | Value |
|---|---|---|
| Create | `project create-from-board --cpn NUCLEO-G564RE --project-name nucleo_g564re` | board template |
| FreeRTOS | `middleware enable-middleware -n FreeRTOS`, `composer resolve-dependencies` | pack 2.2.0 |
| HAL timebase | `HALCore common/timebase_feature/hal_timebase_selection` | `TIM` |
| | `peripherals enable --peripheral TIM6`; `HALCore …/timer_selection` | `TIM6` |
| USB | `peripherals enable --peripheral USB_DRD_FS.DEVICE` | PA11 DM / PA12 DP |
| USBX | `middleware enable-middleware -n USBX` | pack 2.2.0 |
| | `USBX core/basic/usb_core_system/ux_standalone` | `FreeRTOS` |
| | `USBX core/basic/device_class/cdc_acm_class` | `true` |
| | `USBX interfaces/logical_interface/device_controllers_enable` | `true` |
| | `USBX interfaces/resources_allocation/select_the_device_instance` | `USB_DRD_FS.DEVICE` |
| | `USBX core/applicative/usbx_system_stack_size` | `10240` (example 13242) |
| FreeRTOS | `FreeRTOS core/basic/kernel/fpu_mode` | `true` (see §4) |
| | `FreeRTOS core/basic/memory_management/total_heap_size` | `32768` (example 13242) |
| | `FreeRTOS …/advanced_api_selector/more/xEventGroupSetBitFromISR` | `true` (required by USBX, MX2 warning) |
| CRS | `peripherals enable --peripheral CRS` | defaults (read-only) |
| LED | `pinout assign-signal --pin PG3 --signal GPIO`; `pins/PG3/basic/mode` | `OUTPUT`, label `USER_LED` |
| Button | `pins/PC13/basic/mode`, `pull`, `enable_exti`, EXTI mode/trigger | `INPUT`, `DOWN`, `INTERRUPT`, `RISING_FALLING`, label `USER_BUTTON` |
| NVIC | USB `system/nvic/nvic_config@/USB_DRD_FS/priority` | `6` |
| | EXTI13 `…/nvic@/EXTI13/priority` | `10` |
| | TIM6 `system/nvic/nvic_config_global@/TIM6/priority` | `15` |
| USB PMA | `sw-config add-array-element … basic/pma_settings` ×4 (MX2 filled the entries) | see §6 |
| Resolve | `composer resolve-dependencies` (after configuration) | – |

Validation before generation: `ide-project status` exit 0, no unresolved components or packs;
`clock get-clock-status` = "No erroneous values"; `composer list-project-fixes` = none.

Not enabled (deliberately): any UART/LPUART (no UART bridge, no UART logging), HSE, LSE, DMA.
The board template pre-assigns `LPUART1_TX/RX` signals to PA2/PA3, but LPUART1 itself is **not**
enabled (`peripherals list --enabled` = MPU, NVIC, ICACHE, RCC, TIM6, USB_DRD_FS.DEVICE, CRS).

## 3. Clock configuration [MX2] [gen]

| Node | Value |
|---|---|
| Source | HSI 64 MHz (HSIDIV /1) — HSE and LSE OFF |
| PLL1 | M = 32 (2 MHz input, range 2–4 MHz), N = 280 (VCO 560 MHz), P = 2 → **SYSCLK 280 MHz** |
| PLL1 Q / R | 186.67 MHz / 560 MHz (unused) |
| AHB (HCLK) | 280 MHz |
| APB1 / APB2 / APB3 | 140 MHz each (/2) |
| SysTick (FreeRTOS) | HCLK/8 = 35 MHz, tick 1 kHz |
| Voltage scale / flash latency | VOS0 / 6 wait states, programming delay 3 |
| USB kernel clock | **HSI48**, 48 MHz (`mx_rcc_peripherals_clock_config()` → `HAL_RCC_HSI48_Enable()`) |
| CRS | enabled; sync source **USB SOF**, polarity rising, divider 1, reload 47999, FELIM 34, auto-trim off (all read-only in MX2) |

### USB clock accuracy

- Requirement: USB FS device clock ±0.25 % (AN6363, C5 variant, retrieved via [MCP-sidekick]; same
  USB 2.0 FS requirement).
- RM0514 §11.5.5 and §12 [MCP-sidekick]: HSI48 + CRS synchronized to the USB SOF (1 kHz) gives the
  precise USB clock; **without CRS, HSI48 runs at its factory trim subject to process variation**.
- **Finding:** the generated `mx_crs_init()` only calls `HAL_CRS_Init()` and enables the CRS bus clock.
  It does **not** call `HAL_CRS_StartSync()` or `HAL_CRS_EnableAutoTrimming()`, and MX2 1.2.0
  exposes no parameter to do so (all CRS parameters read-only). **As generated, USB clock accuracy
  is not guaranteed.** See §9, item 1, for the proposed fix.
- HAL2 CRS sequence [eSW, usage "CRS in Polling mode"]: `HAL_CRS_Init` → optional
  `HAL_CRS_SetConfig` (default applies otherwise) → `HAL_CRS_StartSync` → optional
  `HAL_CRS_EnableAutoTrimming` → `HAL_CRS_PollForSync`. Default sync source in HAL2 is USB
  (`CRS_SYNC_SOURCE_DEFAULT LL_CRS_SYNC_SOURCE_USB`, `stm32g5xx_drivers/hal/stm32g5xx_hal_crs.c:151`).
  Declarations (`stm32g5xx_hal_crs.h`): `hal_status_t HAL_CRS_StartSync(hal_crs_handle_t *hcrs);`,
  `hal_status_t HAL_CRS_EnableAutoTrimming(hal_crs_handle_t *hcrs);`.

The ST example 13242 instead drives USB from PLL2Q (HSI-derived); that is not CRS-trimmed either.

## 4. FreeRTOS configuration [gen `generated/middleware/FreeRTOSConfig.h`]

| Item | Value | Note |
|---|---|---|
| Kernel / port | 11.3.1 / `ARM_CM33_NTZ` | TrustZone not used |
| `configENABLE_FPU` | **1** | Deviation from example 13242 (0). GCC flags are `-mfpu=fpv5-sp-d16 -mfloat-abi=hard`; without FPU context saving, any task using floating point could corrupt another task's FPU state. |
| Tick | 1000 Hz, SysTick 35 MHz | FreeRTOS owns SysTick |
| Scheduling | preemptive, time slicing, 32 priorities | |
| Heap | **HEAP_4, 32768 bytes** (`ucHeap`) | dynamic allocation only |
| `configMINIMAL_STACK_SIZE` | 128 words | |
| Timer task | prio 2, stack 128 words, queue 10 | |
| `configLIBRARY_MAX_SYSCALL_INTERRUPT_PRIORITY` | **5** | |
| `configLIBRARY_LOWEST_INTERRUPT_PRIORITY` | 15 | kernel (SysTick/PendSV) |
| `INCLUDE_xEventGroupSetBitFromISR` / `INCLUDE_xTimerPendFunctionCall` | 1 / 1 | needed by USBX FreeRTOS port |
| Stack overflow check / malloc-failed hook | 0 / 0 | recommended to enable with the first application code (needs user hook functions) |

Heap consumers (planned): USBX device app thread (`UX_DEVICE_APP_THREAD_STACK_SIZE` 1024),
USBX internal threads (`ux_thread_stack_size` 2048, priorities enum/class 5, DCD 20), application tasks.

## 5. Interrupt priorities

4 priority bits; lower number = more urgent. FreeRTOS-safe range: 5–15.

| IRQ | Priority | Purpose | Calls FreeRTOS? |
|---|---|---|---|
| `USB_DRD_FS_IRQn` | **6** | USB device controller (`HAL_PCD_IRQHandler` → USBX DCD) | yes, via USBX FreeRTOS port → must be ≥ 5 |
| `EXTI13_IRQn` | **10** | USER_BUTTON PC13, both edges | intended (task notification from ISR) |
| `TIM6_IRQn` | **15** | HAL time base (`uwTickPrio = 15`), `HAL_GetTick()` for HAL and USBX `_ux_utility_time_get()` | no |
| SysTick, PendSV | 15 | FreeRTOS kernel | kernel |
| CRS | disabled | – | – |

MX2 defaults were 0 for USB, EXTI13 and TIM6; USB and EXTI13 were raised to stay below the
syscall ceiling; TIM6 follows ST example 13242 (15).

## 6. USB device / USBX configuration

- Instance `USB_DRD_FS` in device (PCD) mode, full speed, embedded PHY, SOF output off,
  LPM/BCD off, bulk double-buffer off. Pins PA11 = `USB_DM` (board label `USB_FS_N`),
  PA12 = `USB_DP` (`USB_FS_P`). [MX2]
- PMA (packet memory) allocation: **superseded by §14** (two CDC ACM functions). Baseline
  layout (one function, identical to example 13242): EP0 IN @0x20, EP0 OUT @0x60,
  EP 0x81 IN @0xA0, EP 0x01 OUT @0xE0, EP 0x82 IN @0x120, 64 bytes each.
- USBX: FreeRTOS mode, device side only, CDC ACM class, descriptors VID 0x0483 (1155) / PID 0x5710
  (22288), "STMicroelectronics" / "STM32 USBD Device", serial `000000000001`, max power 50 mA
  (`USBD_MAX_POWER 50`; descriptor `bMaxPower` = `USBD_CONFIG_MAXPOWER` 0x19 = 25 × 2 mA). CDC endpoints: notification IN 1 (8 B, bInterval 5), data IN 2 (64 B), data OUT 1 (64 B).
- `UX_DEVICE_CLASS_CDC_ACM_TRANSMISSION_DISABLE` is defined (MX2 default, same as the example):
  the callback-based transmission API (`ux_device_class_cdc_acm_write_with_callback`) is
  disabled; `ux_device_class_cdc_acm_write()` blocks the calling task.
- Transfer timeouts: control 10 000 ms, **non-control 50 000 ms** (`ux_api.h`).
- USBX memory pool: static `ux_system_memory_buffer[10240]` in `generated/middleware/mx_usbx_app.c`
  (not from the FreeRTOS heap). MX2 default was 512 bytes; changed to the example's 10240.
- **Transfer architecture:** no DMA on USB_DRD_FS (`USB_DRD_GetDmaStatus()` returns
  `USB_CORE_CONFIG_DISABLED`; no GPDMA request for USB). The CPU copies packets in the USB ISR
  (`USB_DRD_ReadPMA()` / `USB_DRD_WritePMA()`). [src]

## 7. Board configuration (NUCLEO-G564RE, MB2067)

| Item | Finding | Source |
|---|---|---|
| ST-LINK VCP | Wired to **PA2 / PA3** (pin labels `DBG_VCP_TX` / `DBG_VCP_RX`). Both USART2 (AF7) and LPUART1 can drive these pins. The board template assigns LPUART1 signals; ST examples 13240 (board template) and 13242 use **USART2** on PA2/PA3. There is no conflict: the VCP is pin-level wiring, and the instance is a firmware choice. | [MX2] board pack labels; [eSW] examples 13240/13242 |
| VCP solder bridges | **Not verified.** UM3659 could not be retrieved (st.com download timed out 4×); Sidekick does not index UM3659 (KB content up to March 2026). | [docs-cli], [MCP-sidekick] |
| Native USB | PA11/PA12 labelled `USB_FS_N` / `USB_FS_P`. DB2196 lists "USB SNK (FS mode) on USB Type-C connector" for NUCLEO-G564RE. | [MX2]; [MCP-sidekick] DB2196 Rev 23 |
| USB Type-C CC termination / VBUS | **Not verified.** A Type-C host only supplies VBUS after detecting Rd on CC. Whether MB2067 has discrete Rd resistors or relies on the MCU's UCPD (CC1/CC2 on PA8/PA9, ES0656 2.2.7) dead-battery Rd is unknown → check UM3659 before the first USB test. | open |
| HSE | DB2196 lists **24 MHz HSE** for NUCLEO-G564RE; PH0/PH1 are routed through resistor nets R3/R4 (fit unknown). HSE is **not** used in this configuration. | [MCP-sidekick] DB2196; [MX2] labels |
| LSE | PC14/PC15 routed to nets R1/R2; not used. | [MX2] |
| User LED LD1 (green) | **PG3**, push-pull output, active high, initial off | [MX2] mounted parts; [eSW] example 13240 `mx_gpio_default.c` |
| User button B1 | **PC13**, input, pull-down, EXTI line 13 rising/falling | [eSW] example 13240 |
| SWD | PA13/PA14, SWO on PB3 (board template defaults) | [MX2] |

## 8. USB errata ES0656 §2.18.1 (Rev A and Rev Z: applicable, workaround available)

"Buffer description table update completes after CTR interrupt triggers": during OUT transfers the
CTR interrupt fires before the last USB SRAM accesses complete; software must wait **800 ns (FS)**
before reading the buffer. [MCP-errata] The device on this board reports Rev A.

Installed code path (HAL2 2.0.0) [src]:

1. `USB_DRD_FS_IRQHandler()` → `HAL_PCD_IRQHandler()` → `PCD_DRD_EP_ISR_Handler()`
   (`stm32g5xx_drivers/hal/stm32g5xx_hal_pcd.c:2197`).
2. For an OUT endpoint, it clears `CTR_RX`, reads the RX count with
   `USB_DRD_PCD_GET_EP_RX_CNT()`, then copies data with `USB_DRD_ReadPMA()` (`…_hal_pcd.c:2376–2389`;
   control endpoint at `:2294–2338`).
3. `USB_DRD_PCD_GET_EP_RX_CNT` = `USB_DRD_GET_EP_RX_CNT()` (`stm32g5xx_usb_drd_core.c:1714`):

   ```c
   uint16_t USB_DRD_GET_EP_RX_CNT(uint32_t instance, usb_core_phy_chep_t ep_num)
   {
     volatile uint32_t count = USB_DRD_RX_PMA_CNT;

     /* Few cycles for RX PMA descriptor to update */
     while (count > 0U)
     {
       count--;
     }

     return (uint16_t)USB_DRD_GET_CHEP_RX_CNT(instance, ep_num);
   }
   ```

   The same delay exists in `USB_DRD_GET_EP_DBUF0_CNT()` / `…DBUF1_CNT()` (`:1734`, `:1754`).
   `USB_DRD_RX_PMA_CNT` defaults to `10U` behind `#ifndef` (`stm32g5xx_usb_drd_core.h:144`).
4. The USBX STM32 DCD (`middleware/usbx/interfaces/usbx_stm32_device_controllers`) has no additional
   delay; it consumes data already copied by the HAL callbacks.

**Assessment:** a workaround is implemented (undocumented, not labelled as an erratum). Whether it
meets 800 ns is **not guaranteed by construction**: 800 ns = 224 cycles at 280 MHz; ten volatile
iterations are about 80–120 cycles at `-O0` (debug preset), which is less than required on their own.
The ISR entry and HAL dispatch before the read add more time, but that margin shrinks with optimization.

**Proposed regeneration-safe solution (not implemented):** override the iteration count without touching
vendor code, through the documented user stub of the top-level `CMakeLists.txt`:

```cmake
target_compile_definitions(${CMAKE_PROJECT_NAME} PUBLIC
  # Add additional defined symbols here
  USB_DRD_RX_PMA_CNT=<N>   # ES0656 2.18.1: >= 800 ns at SYSCLK, value from measurement
)
```

`N` must come from a measurement on target (DWT cycle counter around `USB_DRD_GET_EP_RX_CNT()` in
the release optimization level), which needs authorization to connect to the board. Verify that the
stub survives regeneration before relying on it.

## 9. Known limitations and open issues

1. **CRS not started (USB clock accuracy).** MX2 1.2.0 generates no `HAL_CRS_StartSync()` /
   `HAL_CRS_EnableAutoTrimming()`. Proposed fix: implement the weak `post_system_init_hook()` of
   `generated/hal/mx_system.c` in a user file (`app/Src/clock_recovery.c`) that calls
   `HAL_CRS_StartSync(mx_crs_gethandle())` and `HAL_CRS_EnableAutoTrimming(mx_crs_gethandle())`.
   Pending approval; record in `MANUAL_STEPS.md` when implemented.
2. **Generated `main.c` does not start USBX or FreeRTOS.** `main()` only calls `mx_system_init()`. The
   integration follows ST example 13242: `app_usbx_init()` (creates the USBX device thread), then
   `vTaskStartScheduler()`. That is application code for the next phase (in `main.c` user code and `app/`).
3. **Baseline image is not yet a runnable USB device.** Because nothing references them,
   `--gc-sections` discards `ucHeap`, `ux_system_memory_buffer`, `app_usbx_init` and
   `vTaskStartScheduler`. The HAL init path (USB PCD init and IRQ, CRS init, GPIO, TIM6) is linked.
4. **USB errata 2.18.1 margin** unverified (§8).
5. **Board documentation gap:** UM3659 not retrievable; VCP solder bridges and Type-C CC/VBUS
   arrangement unverified (§7).

## 10. Flash and RAM utilization (debug build, baseline)

From `build/debug_GCC_NUCLEO-G564RE/nucleo_g564re.map` (ROM 512 KiB @0x08000000, RAM 112 KiB @0x20000000):

| Region | Used | Share |
|---|---|---|
| Flash (`.vectors` 824 + `.text` 36 560 + `.rodata`/tables 88 + `.data` image 144) | 37 616 B (36.7 KiB) | 7.2 % |
| RAM (`.data` 144 + `.bss` 1 928 + `.heap` 512 + `.stack` 1 024) | 3 608 B (3.5 KiB) | 3.1 % |

These figures exclude the discarded FreeRTOS heap and USBX pool (§9.3). Expected RAM once
integrated: about 3.5 + 32 (`ucHeap`) + 10 (USBX pool) ≈ **46 KiB**, to be measured.

## 11. Generated and user-owned file boundaries

From `.settings/exported-files.json`:

| fileGroup | Count | Content |
|---|---|---|
| `generated` | 52 | `generated/hal/*`, `generated/middleware/*` (FreeRTOSConfig.h, mx_usbx_*.c/h, ux_user.h, …), `cmake/*.cmake`, `CMakePresets.json` |
| `project_file` | 17 | `CMakeLists.txt` (top level; user stubs) and per-folder `CMakeLists.txt` |
| `user_code` | 2 | `main.c`, `main.h` |
| `RTE` | 5 | `user_modifiable/Device/STM32G564RET3/{startup_stm32g564xx.c, stm32g564xe_flash.ld, system_stm32g5xx.c}`, `user_modifiable/_debug_GCC_NUCLEO-G564RE/{Pre_Include_Global.h, RTE_Components.h}` |
| `pack` | 1383 | `stm32g5xx_drivers/`, `stm32g5xx_dfp/`, `arch/`, `middleware/`, `utilities/`, `misc/` |

## 12. Build and regeneration results

| Step | Result |
|---|---|
| `cube cube-agentic-ai-build --check-project .` | `READY`, preset `debug_GCC_NUCLEO-G564RE`, bundles cmake 4.0.1+st.3, ninja 1.13.1+st.1, gnu-tools-for-stm32 14.3.1+st.2 |
| `cube cmake -S . --preset debug_GCC_NUCLEO-G564RE` | exit 0 |
| `cube cmake --build build/debug_GCC_NUCLEO-G564RE` | exit 0, 156 steps, **0 warnings, 0 errors** |
| Baseline commit | `632bc69` |
| Regeneration with no configuration change | `git status` empty: `.ioc2`, all generated files, `exported-files.json` and vendored sources byte-identical; no new `_bckp` |
| Clean reconfigure + rebuild after regeneration | exit 0, 0 warnings; ELF SHA-256 identical before/after (`325970C63F0257A1A938D21B1A0D7907A671F8A67A8D3213414E286223062C2F`) |
| Nondeterministic generated content | none observed (`exported-files.json` keeps its `timestamp` when no file changes) |
| Manual patches required | none |

## 13. Phase 3 changes (2026-11-30)

| Area | Change | How |
|---|---|---|
| USBX | `core/basic/usb_core_system/more/ux_periodic_rate` 100 → **1000** (= `configTICK_RATE_HZ`; `UX_MS_TO_TICK()` was 10× too short) | CubeMX2 CLI; `_Static_assert` in `app/Src/usb_log.c` |
| FreeRTOS | `core/basic/memory_management/static_memory_allocation` = **true** (`configSUPPORT_STATIC_ALLOCATION 1`; idle/timer memory provided by the kernel) | CubeMX2 CLI |
| Build targets | `.debug_GCC+NUCLEO-G564RE` **and** `.release_GCC+NUCLEO-G564RE` (`-Os`); new preset `release_GCC_NUCLEO-G564RE`, `user_modifiable/_release_GCC_NUCLEO-G564RE/` | `ide-project generate --build-target` (repeatable) |
| CRS | **Started**: `HAL_CRS_StartSync()` + `HAL_CRS_EnableAutoTrimming()` in `post_system_init_hook()` (`app/Src/clock_recovery.c`); resolves §3 / §9 item 1 | user hook |
| main | `main()` → `app_main()`: usb_log + heartbeat tasks, `app_usbx_init()`, `vTaskStartScheduler()`; resolves §9 items 2–3 | `main.c` user code |
| CDC ACM callbacks | forwarded to `app/` by the approved patch `usb-log-cdc-forward` | `tools/apply_generated_patches.py` |
| Logging | see [usb-transmission-architecture.md](usb-transmission-architecture.md) | `app/Src/usb_log.c` |

Application tasks (static): heartbeat priority 3 (384 words), usb_log TX priority 1 (512 words).
USBX device app thread priority 10 (generated, 1024 words from the FreeRTOS heap).

Memory (linker map, 512 KiB flash / 112 KiB RAM):

| Build | Flash | RAM (static) |
|---|---|---|
| debug `-O0` | 62 856 B (12.0 %) | 57 224 B (49.9 %) |
| release `-Os` | 33 488 B (6.4 %) | 57 184 B (49.9 %) |

Main RAM items (debug map): `ucHeap` 32 768 B, `ux_system_memory_buffer` 10 240 B, log queue storage
4 096 B, TX stack 2 048 B, heartbeat stack 1 536 B. Runtime heap use: heartbeat diagnostics
(`heap=<free>/<min-ever-free>`).

USB errata §2.18.1 update: compiled `USB_DRD_GET_EP_RX_CNT()` loop is 6 instructions/iteration in both
builds → ≈ 80–100 cycles (≈ 0.3 µs) for the default 10 iterations; see [KNOWN_ISSUES.md #4](KNOWN_ISSUES.md).

Regeneration test (Phase 3): unchanged regeneration → no diff; deleted patched file → regenerated
pristine and re-patched identically; debug and release ELF bit-identical after rebuild.

## 14. Dual CDC ACM (2026-12-03)

Second USB CDC ACM function (data port) next to the debug log port. CubeMX2 1.2.0 generates
one CDC ACM instance only, so the USBX device initialization is app-owned
([MANUAL_STEPS.md](MANUAL_STEPS.md), AGENTS.md §2).

| Area | Change | How |
|---|---|---|
| FreeRTOS | `core/basic/memory_management/total_heap_size` 32768 → **16384** (measured peak 4 760 B, before this change) | CubeMX2 CLI (commit `8700de5`) |
| USBX | `core/applicative/usbx_device_generate_init_code` = **false** (no generated device thread) | CubeMX2 CLI |
| USBX | `core/basic/device_class/device_core/more/ux_slave_request_data_max_length` 2048 → **512** (`UX_SLAVE_REQUEST_DATA_MAX_LENGTH`) | CubeMX2 CLI |
| USB PMA | `USB_DRD_FS.DEVICE` `basic/pma_settings`: 9 entries (below) | CubeMX2 CLI |
| USBX init | `app/Src/usb_device.c`: pool, descriptors of both functions, stack, two class instances, start task | user code |
| Logging | `app/Src/usb_log.c`: two independent ports; 16 × 256 B debug queue, 8 × 256 B data queue; a cut message keeps its CR LF | user code |
| Test traffic | heartbeat sends `test seq=<n> t=<ms>` on the data port every 1 s and a `data …` status line on the debug port every 5 s | `app/Src/heartbeat.c` |
| Patches | `usb-log-cdc-forward` retired; no active patch | `tools/apply_generated_patches.py` |

USB interfaces: 0/1 = debug port (IAD + CDC control + data), 2/3 = data port. Device class
composite (0xEF/0x02/0x01), VID/PID unchanged (0x0483/0x5710).

PMA layout (2048 B; buffer descriptor table 0x00–0x3F, 8 B per endpoint number):

| Entry | Endpoint | Use | Address | Size |
|---|---|---|---|---|
| 0 | EP7 OUT | **reservation only** (never opened): keeps buffers clear of the BDT | 0x20 | 32 |
| 1 | 0x80 | EP0 IN | 0x40 | 64 |
| 2 | 0x00 | EP0 OUT | 0x80 | 64 |
| 3 | 0x81 | debug: notification IN (MPS 8, bInterval 5) | 0xC0 | 64 |
| 4 | 0x01 | debug: bulk OUT | 0x100 | 64 |
| 5 | 0x82 | debug: bulk IN | 0x140 | 64 |
| 6 | 0x83 | data: notification IN | 0x180 | 64 |
| 7 | 0x03 | data: bulk OUT | 0x1C0 | 64 |
| 8 | 0x84 | data: bulk IN | 0x200 | 64 |

PMA used: 0x240 = 576 of 2048 B. Endpoint numbers 0..4 of 8.

USBX memory pool (10 240 B, `APP_DEFAULT_STACK_SIZE`, now `s_usbx_pool` in `usb_device.c`; the
generated `ux_system_memory_buffer` is discarded by `--gc-sections`): 6 data endpoint buffers ×
512 B = 3 KiB (was 3 × 2048 B = 6 KiB with one function), plus the control buffer (256 B) and
the device, interface, endpoint and class structures. Not yet measured on target.

FreeRTOS heap: the generated USBX device thread (1024 words + TCB, about 4.2 KB) is no longer
created; the second CDC ACM instance adds 3 endpoint semaphores and its class mutexes
(estimate < 0.5 KB). Measure with the heartbeat `rtos=` field.

Tasks (static): heartbeat 3 (384 words), usb_mgr 2 (256 words; starts the controller, then
handles USB subsystem recovery, usb-transmission-architecture.md §6; was the one-shot usb_start
task), usb_log_tx 1 (512 words), usb_data_tx 1 (512 words).

Memory (`arm-none-eabi-size -A`, 512 KiB flash / 112 KiB RAM):

| Build | Flash | RAM (static: `.data` + `.bss` + newlib heap + main stack) |
|---|---|---|
| debug `-O0` | 77 080 B (75.3 KiB, 14.7 %) | 50 416 B (49.2 KiB, 44.0 %) |
| release `-Os` | 47 152 B (46.0 KiB, 9.0 %) | 50 376 B (49.2 KiB, 43.9 %) |

Compared with commit `8700de5` (16 KiB heap, one port): +5.6 KB static RAM (data queue 2 KiB,
data TX stack 2 KiB, start task stack 1 KiB, TCBs and queue control blocks).

Regeneration test: regeneration after the change leaves the working tree byte-identical; debug
and release ELFs rebuild bit-identical. Build: 0 warnings in both configurations.
