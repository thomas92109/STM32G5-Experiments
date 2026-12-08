# Baseline configuration: NUCLEO-G564RE · HAL2 · FreeRTOS · USBX CDC ACM

Phase 2 baseline, 2026-11-29. Baseline commit: `632bc69`.
**Phase 3 changes (2026-11-30, `981784c`) are summarized in [§13](#13-phase-3-changes-2026-11-30);
where they differ, §13 supersedes §1–§12.** Later additions: §14 dual CDC ACM, §15 internal ADC
and DTS telemetry (adds interrupt priorities to §5), §16 USB device identity.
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
| GNU Arm GCC (bundle) | 14.3.1+st.2 (15.3.1 available, held: CubeMX2 1.2.0 generates `GCC.14.3.1.cmake`, §19) | – |
| CMake / Ninja (bundles) | 4.4.3+st.1 / 1.13.2+st.1 (until 2026-12-08: 4.0.1+st.3 / 1.13.1+st.1) | – |
| st-arm-clangd (bundle, editor only) | 23.1.0+st.3 (until 2026-12-08: 19.1.2+st.3) | – |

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

Since 2026-12-06: `ADC1_IRQn` 7, `GPDMA1_CH0_IRQn` 7, `DTS_IRQn` 8 ([§15.5](#155-interrupt-priorities-update-to-5)).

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
| Test traffic | heartbeat sends `test seq=<n> t=<ms>` on the data port every 1 s and a `data …` status line on the debug port every 5 s (**replaced by CSV telemetry in §15**) | `app/Src/heartbeat.c` |
| Patches | `usb-log-cdc-forward` retired; no active patch | `tools/apply_generated_patches.py` |

USB interfaces: 0/1 = debug port (IAD + CDC control + data), 2/3 = data port. Device class
composite (0xEF/0x02/0x01), VID/PID unchanged (0x0483/0x5710; changed to 0x1209/0x0001 with a
UID serial number in §16).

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

## 15. Internal ADC and DTS telemetry (2026-12-06)

Branch `feature/internal-adc-telemetry`. ADC1 samples the internal channels VREFINT, VSENSE
(temperature sensor) and VDDCORE; the digital temperature sensor (DTS) measures independently.
The second CDC ACM port (data) carries CSV telemetry instead of the former `test seq=` lines.
Application code: `app/Src/adc_telemetry.c`, `app/Inc/adc_telemetry.h`. Everything else is
CubeMX2 configuration; no generated file is patched for this feature.

### 15.1 CubeMX2 configuration [MX2] [gen]

| Resource | Parameter | Value | Result in generated code |
|---|---|---|---|
| TIM15 | prescaler / period / TRGO | 279 / 999 / UPDATE | 280 MHz / 280 / 1000 = **1 kHz** TRGO (`mx_tim15.c`) |
| TIM26 | prescaler / period / TRGO | 27999 / 999 / UPDATE | 280 MHz / 28000 / 1000 = **10 Hz** TRGO (`mx_tim26.c`) |
| RCC | ADC kernel clock | TIM kernel clock (280 MHz) / ADCDIV 4 | **70 MHz** (`HAL_RCC_ADC_SetKernelClkPrescaler(HAL_RCC_ADC_PRESCALER4)`) |
| ADC12.ADC1 | channels, ranks | VREFINT (ch18) rank 1, VSENSE (ch16) rank 2, VDDCORE (ch17) rank 3 | `mx_adc1.c` |
| ADC12.ADC1 | resolution, sampling time | 12 bit, 848.5 cycles on every rank | `HAL_ADC_SAMPLING_TIME_848CYCLES_5` |
| ADC12.ADC1 | trigger | `trigger_src` = false (hardware), TIM15_TRGO, rising edge, single (not continuous) | `HAL_ADC_REG_TRIG_TIM15_TRGO` |
| ADC12.ADC1 | overrun | PRESERVED | `HAL_ADC_REG_OVR_DATA_PRESERVED` |
| ADC12.ADC1 | DMA | GPDMA1_CH0, circular (linked list), halfword to halfword, low priority | `HAL_DMA_SetConfigPeriphLinkedListCircularXfer()` |
| NVIC | ADC1 / GPDMA1_CH0 / DTS | enabled, priority 7 / 7 / 8 | see §5 update below |
| DTS | reference clock, trigger | PCLK (140 MHz), TIM26_TRGO | `HAL_DTS_TRIGGER_TIM26_TRGO` |
| DTS | sampling time | 15 FM(T) cycles (as ST example 12967) | `HAL_DTS_SAMPLING_TIME_15_CYCLES` |
| DTS | `high_speed_clock_division` | 127 (maximum) | `0x7F`; see 15.2 and KNOWN_ISSUES #10 |
| HALCore | modules | ADC, DMA (+ linked list), DTS, TIM enabled by MX2 | `stm32g5xx_hal_conf.h` |

The ADC, DMA, timers and DTS are initialized by the generated `mx_system_init()`. The telemetry
task starts them once the scheduler runs, because the HAL timeouts use `HAL_GetTick()` (TIM6),
which BASEPRI masks before the scheduler starts.

### 15.2 Verification against ST documentation

| Requirement | Source | Value | This design |
|---|---|---|---|
| ADC clock | DS14920 Rev 1 Table 66 [docs-cli] | fADC 1.5–80 MHz | 70 MHz |
| VREFINT sampling | DS14920 [docs-cli] | tS_vrefint ≥ 4.3 µs | 848.5 / 70 MHz = 12.1 µs |
| VSENSE sampling | DS14920 [docs-cli] | tS_temp ≥ 9 µs | 12.1 µs |
| VDDCORE sampling | DS14920 [docs-cli] | ≥ 1 µs | 12.1 µs (256.5 cycles = 3.66 µs would be too short for VREFINT and VSENSE) |
| Start-up times | DS14920 [docs-cli] | ADC regulator ≤ 10 µs, VREFINT ≤ 4.4 µs, sensor 25.2 µs | first trigger 1 ms after start |
| VREFINT_CAL | DS14920 [docs-cli]; LL header [src] | 0x08FFF810, 30 °C, VDDA 3.3 V | VREF+ = VREFINT_CAL × 3300 / mean(VREFINT) |
| TS_CAL1 / TS_CAL2 | DS14920 Table 77 [docs-cli] | 0x08FFF814 at 30 °C / 0x08FFF818 at **140 °C**, 3.3 V | constants in `adc_telemetry.c`; the LL header says 110 °C (KNOWN_ISSUES #11) |
| Sensor slope | DS14920 [docs-cli] | Avg_Slope typ 2 mV/°C | board: (1101 − 812) LSB / 110 °C = 2.12 mV/°C (an 80 °C span would give 2.9 mV/°C), confirming 140 °C |
| VDDCORE scale | RM0514 / DS14920 [docs-cli, MCP-sidekick] | no divider documented; VCORE VOS0 1.30 / 1.36 / 1.40 V min/typ/max | V = mean × VREF+ / 4095; measured 1.347–1.356 V |
| Calibration area | RM0514 [MCP-sidekick] | 16/32-bit reads, MPU non-cacheable | generated MPU region 0 (0x08FFE000–0x08FFFFFF, RO, non-cacheable); 16-bit reads |
| Overrun | RM0514 [MCP-sidekick] | OVRMOD = 0: DMA requests stop at overrun | detected (OVR IT), counted, conversions and DMA restarted |
| DTS clock | RM0514 §27.3.6, DTS_CFGR1 [MCP-sidekick] | calibration counter clock < 1 MHz; HSREF_CLK_DIV ≤ 127 | 140 MHz / 127 = 1.10 MHz, not achievable at PCLK1 140 MHz (KNOWN_ISSUES #10) |
| DTS formula | RM0514 §27.3.7 [MCP-sidekick]; HAL [src] | T = T0 + (PCLK × SMP / DR − 100 × FMT0) / RAMP | `HAL_DTS_GetSensorTemperature()` (whole °C) |
| DTS trigger | RM0514 [MCP-sidekick]; HAL [src] | `tim26_trg_ck`; HW trigger: no `HAL_Delay()` in the start path | `HAL_DTS_StartSensor_IT()`, RDY wait ≤ 1 ms at start-up only |
| Errata | ES0656 Rev 1 [MCP-errata] | ADC 2.6.1–2.6.5, no DMA/TIM15/TIM26/DTS errata | 2.6.1–2.6.3 (dual mode, injected, SMPTRIG) and 2.6.4 (SMPS pin noise) not applicable; 2.6.5 (VDDA current) no functional impact |
| Reference examples | eSW, STM32CubeG5 `55256c5` [eSW] | 12940 trigger_timer_dma, 12939 temperature_sensor, 12967 DTS HW trigger IT (all NUCLEO-G564RE) | same API sequence |

### 15.3 Resource accounting (AGENTS.md §9.7)

| Item | ADC1 path | DTS path |
|---|---|---|
| Transfer mechanism | TIM15 TRGO → 3 conversions → GPDMA1_CH0 circular; no per-conversion interrupt | TIM26 TRGO → hardware measurement → DTS end-of-measure IT (10 Hz) |
| DMA | GPDMA1 channel 0, request ADC1, halfword, linked-list node `DMA_Node_ADC1` (36 B) | none |
| Buffers / SRAM | `s_adc_buf` 200 sequences × 3 × 2 B = 1 200 B in `.bss` (DCACHE off, no maintenance); task stack 2 048 B + TCB | – |
| Interrupt rate | DMA half/complete: 20 /s (every 100 sequences); ADC1 IRQ only for OVR | 10 /s |
| Priorities | ADC1 7, GPDMA1_CH0 7 (both call `xTaskNotify…FromISR`, ≥ 5) | DTS 8 (no FreeRTOS call) |
| Completion notification | task notification bits (block 0 / block 1 / error / stopped) to `adc_tlm` (priority 2, static) | counter and timestamp only; the task reads the latest result |
| Processing | task averages 100 sequences per channel (the half the DMA is not writing), computes VREF+, VDDCORE, analog temperature, submits one CSV line with `usb_log_port_printf()` (never waits) | `HAL_DTS_GetSensorTemperature()` in the task, re-read if a new measurement completed meanwhile |
| Errors and recovery | ADC OVR → `adc_ovr`; GPDMA transfer error → `dma_err`; both restart conversions + DMA. No DMA event for 500 ms → `timeouts`, restart. DMA event with the previous block unprocessed → `proc_ovr` | `HAL_DTS_GetSensorTemperature()` failure → `derr` |
| Remaining blocking | start-up only: HAL ADC enable/calibration and DTS RDY wait (bounded HAL busy-waits, µs to ≤ 1 ms, in the task); on error recovery `HAL_ADC_REG_StopConv_DMA()` waits ≤ 2 ms for ADSTP. No polling during normal operation | none |

Order inside the circular buffer is only guaranteed from a fresh start, so every error restarts
both conversions and DMA from the buffer start. TIM15, TIM26 and the DTS keep running.

### 15.4 CSV format (data port)

Format until 2026-12-08 (VREF+ from VREFINT). Since VREFBUF, see §18.3: new column
`vref_chk_mv` and `vref_mv` = VREFBUF voltage.

On connect, and again after any data-port drop, the task sends a comment line and the column line:

```
# adc_telemetry: ADC1 12-bit, TIM15 1000 seq/s, mean of 100 seq per line; VREFINT_CAL=1514@3300mV TS_CAL1=812@30C TS_CAL2=1101@140C cal_valid=1; DTS TIM26 10 Hz
t_ms,block,seq,vrefint_raw,vsense_raw,vddcore_raw,vref_mv,vddcore_mv,t_adc_c,t_dts_c,dts_n,adc_ovr,dma_err,proc_ovr,restarts
18200,182,18200,1509.15,816.54,1680.91,3310.6,1358.9,32.73,33,181,0,0,0,0
```

`t_ms` = tick of the DMA event that completed the block; `block` = blocks reported; `seq` = last
sequence number of the block (100 per block); raw columns = mean of 100 samples (counts);
`t_dts_c` = latest DTS result (whole °C), `dts_n` = DTS measurements completed. The header is
resent when the data-port drop counters rise, because `usb_log` drops a queued message later in
its TX task (DTR low, fault), so a host that opens the port at any time gets the header right
before its first data line. Lines are not sent while the port is closed or latched; the heartbeat
`adc … drop=` counts lines refused at submission.

Debug-port additions (every 5 s): `stk … adc=<free bytes>` and
`adc run cal ev blk ovr dmaerr povr to rst sfail=<n>/<step> per=<min>..<max> lat dts per derr drop`.
The data-port test traffic of §14 is removed.

### 15.5 Interrupt priorities (update to §5)

| IRQ | Priority | Purpose | Calls FreeRTOS? |
|---|---|---|---|
| `ADC1_IRQn` | **7** | ADC overrun (OVR) only | yes (`xTaskNotifyAndQueryFromISR`) |
| `GPDMA1_CH0_IRQn` | **7** | ADC DMA half/complete/error, 20 /s | yes |
| `DTS_IRQn` | **8** | DTS end of measurement, 10 /s | no (`xTaskGetTickCountFromISR` only) |

Unchanged: USB 6, EXTI13 10, TIM6 15, SysTick/PendSV 15.

### 15.6 Build, regeneration and memory

`pwsh tools/regenerate.ps1` (new check `app-adc-telemetry-source`), then `cube cmake` for both
presets: 169 steps, **0 warnings**. A second regeneration left the working tree unchanged
(status, diff and untracked-file hashes identical) and clean rebuilds gave bit-identical debug
and release ELFs.

Memory (map file, 512 KiB flash / 112 KiB RAM):

| Build | Flash | RAM (static: `.data` + `non_cacheable_area` + `.bss` + newlib heap + main stack) |
|---|---|---|
| debug `-O0` | 97 116 B (94.8 KiB, 18.5 %) | 54 252 B (53.0 KiB, 47.3 %) |
| release `-Os` | 57 124 B (55.8 KiB, 10.9 %) | 54 220 B (52.9 KiB, 47.3 %) |

Compared with the §14 table (taken before the USB recovery commit `989b9fc`): flash +20.0 KB debug,
+10.0 KB release (HAL ADC/DMA/DTS/TIM drivers, generated init, telemetry module); RAM +3.8 KB
(1 200 B DMA buffer, 2 048 B task stack, TCB, statistics, HAL handles). The FreeRTOS heap is
unchanged (task statically allocated): `rtos=15408/15408`.

`generated/hal/mx_adc1.c` places the DMA node in section `non_cacheable_area`, which the linker
script does not define: GNU ld places it as an orphan between `.data` and `.bss` (SRAM, about
0x200002E8), outside the start-up copy and zero ranges. This is harmless: the HAL writes every
node register (`DMA_FillNodeConfig()`, `STM32_WRITE_REG`) before the DMA uses it, and DCACHE is
off. KNOWN_ISSUES #12.

### 15.7 Hardware test results (2026-12-06)

NUCLEO-G564RE (ST-LINK SN …3834, device 0x44A Rev A), programmed with the cubeprog MCP, no
option-byte access. Host script: both COM ports opened with DTR asserted, lines time-stamped.

| Test | Image | Result |
|---|---|---|
| Baseline 120 s | debug `3EF5587C…4238E` | 1 203 lines, device `t_ms` step exactly 100 ms, `block` +1, `seq` +100, no gap; block and DTS periods `per=100..100`; `adc_ovr`/`dma_err`/`proc_ovr`/`restarts`/`timeouts` 0; `lat=0` ms; heartbeat `miss=0 late=0ms` |
| Plausibility | debug | VREF+ 3 310.97 ± 0.24 mV (ST-LINK reports 3.29 V); VDDCORE 1 356.1 ± 1.9 mV (VOS0 typ 1.36 V); `t_adc` 32.80 ± 0.06 °C, `t_dts` 33.0 °C, mean difference −0.25 °C |
| Data port stalled (open, not read) 60 s | debug | data port one timeout, `fault=1` (`last=0x15`), later lines refused; debug port every block, `to=0`; acquisition unaffected (`per=100..100`, 0 overruns); heartbeat `miss=0 late=0ms` |
| Both ports latched (debug port then stalled) | debug | `usb inc=1 rec=1 rfail=0 gaveup=0`, both ports `fault=0 rec=1`; data port re-enumerated, header received 1 s after reopening, then 819 consecutive lines; acquisition unaffected; heartbeat `miss=0 late=0ms` |
| Release 90 s | release `1FD4AF7D…D747` | 902 lines without gap, `per=100..100`, 0 overruns; VREF+ 3 313.4 mV, VDDCORE 1 346.7 ± 0.2 mV, `t_adc` 32.39 °C, `t_dts` 33 °C; heartbeat `miss=0 late=0ms` |

Minimum free stack (bytes, of the allocation): debug: heartbeat 436 / 1 536, usb_log_tx 1 404 /
2 048, usb_data_tx 1 400 / 2 048, usb_mgr 520 / 1 024 (after a recovery), adc_tlm 628 / 2 048.
Release: 524, 1 524, 1 528, 868, 764.

Not exercised on hardware: the ADC overrun, DMA error and block-timeout restart paths (no fault
occurred; forcing one needs a debugger session or a test build), and a cable pull, since the USB
code did not change (§5 of usb-transmission-architecture.md applies).

`dts_n` advances by 0, 1 or 2 between some consecutive lines in the debug build: TIM26 and TIM15
run free with a fixed phase, and a DTS completion close to a block boundary falls before or after
the task reads the counter. The DTS period itself is 100 ms (`per=100..100`).

## 16. USB device identity (2026-12-06)

Standard and rationale: [usb-device-identity.md](usb-device-identity.md). DTS: the 1.10 MHz
calibration clock is accepted for this experimental project (KNOWN_ISSUES #10, decision
2026-12-06); APB clocks unchanged; ADC/DMA error-injection tests deferred.

| Area | Change | How |
|---|---|---|
| USBX | `usbd_vid` 1155 → **4617 (0x1209)**, `usbd_pid` 22288 → **1 (0x0001)** (pid.codes test PID, development only) | CubeMX2 CLI |
| USBX | `usbd_manufacturer_string` → `NUCLEO-G5 Development`, `usbd_product_string` → `NUCLEO-G564RE Log and Telemetry` (superseded 2026-12-07, §17) | CubeMX2 CLI |
| USBX | `usbd_serial_number` → 24 zeros (placeholder, not sent) | CubeMX2 CLI |
| Serial number | 96-bit UID via `HAL_GetDeviceUniqueID()`, 24 hex digits | `app/Src/usb_identity.c` |
| Interface strings | index 4 `NUCLEO-G564RE Debug Log` (interfaces 0/1), index 5 `NUCLEO-G564RE ADC Telemetry` (interfaces 2/3) | `app/Inc/usb_identity.h`, `app/Src/usb_device.c` |
| String framework | app-owned, passed to `ux_device_stack_initialize()` (also on recovery) | `app/Src/usb_device.c` |
| Diagnostics | debug port `usb … sn=<serial>` every 5 s | `app/Src/heartbeat.c` |
| Host tool | `tools/usb_ports.py`: ports by VID/PID/serial with interface role | PySerial 3.5 |
| Patch check | `app-usb-identity-source` | `tools/apply_generated_patches.py` |

Build: 0 warnings (debug, release). A regeneration left the tree unchanged; clean rebuilds were
bit-identical to the tested images (debug `6072DD8D…206EEA`, release `31DF34C5…0DEB2B`).
Heap and stack allocations unchanged (FreeRTOS heap 16 384 B, newlib heap 4 096 B, main stack
1 024 B, task stacks as before).

| Build | Flash | RAM (static) |
|---|---|---|
| debug `-O0` | 97 868 B (18.7 %) | 54 436 B (47.5 %) |
| release `-Os` | 57 564 B (11.0 %) | 54 396 B (47.4 %) |

Hardware results (2026-12-06, PySerial 3.5 in an isolated venv, Windows 11):

| Test | Result |
|---|---|
| UID by SWD (cubeprog `-r32 0x08FFF800 12`) | `002B002F 3434510F 36373335` → expected serial `363733353434510F002B002F` |
| Enumeration (debug image) | VID 0x1209, PID 0x0001, serial `363733353434510F002B002F` on the parent and, through PySerial, on both ports; COM6 = interface 0 "NUCLEO-G564RE Debug Log", COM7 = interface 2 "NUCLEO-G564RE ADC Telemetry" (Windows bus-reported description); `tools/usb_ports.py` exit 0 |
| Telemetry 60 s | 601 consecutive CSV lines, `t_ms` step 100 ms, 0 overruns/restarts; heartbeat `miss=0 late=0ms`; `sn=` matches |
| MCU reset (SWD connect, software reset) | uptime restarted; same serial, same COM6/COM7 and roles |
| USB subsystem recovery (both ports stalled until latched) | `usb inc=1 rec=1 rfail=0 gaveup=0`, both ports `fault=0 rec=1`; after re-enumeration same serial, COM6/COM7 and roles; CSV header resent, lines consecutive after the recovery; heartbeat `miss=0 late=0ms` |
| Release image 60 s | same identity and roles; 602 consecutive lines; 0 overruns; heartbeat `miss=0 late=0ms` |

Minimum free stack (bytes): debug: heartbeat 444, usb_log_tx 1 408, usb_data_tx 1 404, usb_mgr 520
(after recovery), adc_tlm 628; release: 492, 1 520, 1 524, 868, 780. FreeRTOS heap
`rtos=15400/15400`.

## 17. USB manufacturer/product strings, release v0.3.0 (2026-12-07)

User decisions (2026-12-07): VID/PID 0x1209:0x0001 approved for private in-house development
(KNOWN_ISSUES #13); manufacturer `Spectral Labs` is the default for this project family, the
product string is chosen per project. Rules: AGENTS.md §2 "App-owned USB string framework";
standard: [usb-device-identity.md](usb-device-identity.md). DTS clock, VID/PID, memory
allocations and acquisition architecture unchanged.

| Area | Change | How |
|---|---|---|
| USBX | `usbd_manufacturer_string` → **`Spectral Labs`**, `usbd_product_string` → **`STM32G5 Telemetry`** | CubeMX2 CLI (`sw-config set-parameter-value`, `project save`) |
| Generated | `ux_stm32_device_descriptors_config.h`: `USBD_MANUFACTURER_STRING`, `USBD_PRODUCT_STRING` (only change besides the `exported-files.json` checksum/timestamp) | `pwsh tools/regenerate.ps1` |
| Unchanged | serial number (96-bit UID), interface strings (indices 4/5), `app/` code | – |
| Host tool | `tools/usb_ports.py`: manufacturer/product of the parent USB device (Windows: hub descriptor request; Linux: PySerial/sysfs), interface string, `strings` source field | Python standard library + PySerial |

Build: 0 warnings (debug, release). A second regeneration left the working tree unchanged; clean
rebuilds were bit-identical. Tested images (built from the committed content): debug
`64A49A9C…824057`, release `95806241…E1205E`.

| Build | Flash | RAM (static) |
|---|---|---|
| debug `-O0` | 97 816 B (18.7 %) | 54 412 B (47.4 %) |
| release `-Os` | 57 528 B (11.0 %) | 54 372 B (47.4 %) |

(−52 B flash and −24 B RAM against §16, from the shorter strings in the library's and the
application's string frameworks.) FreeRTOS heap 16 384 B, newlib heap 4 096 B, main stack
1 024 B, task stacks unchanged.

Hardware results (2026-12-07, Windows 11, PySerial 3.5):

| Test | Result |
|---|---|
| `tools/usb_ports.py` (debug and release image) | COM6: manufacturer `Spectral Labs`, product `STM32G5 Telemetry`, serial `363733353434510F002B002F`, interface 0, role debug, "NUCLEO-G564RE Debug Log"; COM7: same device strings and serial, interface 2, role data, "NUCLEO-G564RE ADC Telemetry"; `strings` = `usb` (read from the device descriptors); exit 0 |
| Windows PnP | parent `USB\VID_1209&PID_0001\363733353434510F002B002F` (usbccgp) bus-reported description `STM32G5 Telemetry`; functions MI_00/MI_02 unchanged (COM6/COM7); new strings visible without removing the device |
| Telemetry 60 s, debug | 602 consecutive CSV lines, `t_ms` step 100 ms, block step 1, 0 overruns/DMA errors/restarts; heartbeat `miss=0 late=0ms`; `sn=` matches |
| Both ports stalled 15 s (debug) | no latch (`to=0`): the Windows usbser buffers absorbed the data; telemetry continuous, heartbeat `miss=0`. USBX recovery itself is unchanged since §16 (passed there) |
| Telemetry 60 s, release (after reset by programming) | same identity, COM numbers and roles; 602 consecutive lines; 0 overruns; heartbeat `miss=0 late=0ms` |

Minimum free stack (bytes): debug: heartbeat 444, usb_log_tx 1 408, usb_data_tx 1 412, usb_mgr
744, adc_tlm 628; release: 500, 1 528, 1 524, 868, 764. FreeRTOS heap `rtos=15400/15400`.

## 18. VREFBUF 2.9 V as ADC reference (2026-12-08)

User decisions (2026-12-08): VREF+ is driven by the internal voltage reference buffer at 2.9 V;
the ADC conversions use that voltage, VREFINT is kept only as a plausibility check.

### 18.1 Board modification (hardware)

NUCLEO-G564RE (MB2067) schematic (provided by the user): STM32G564RET3 LQFP64 has separate
VREF+ (pin 28) and VREF− (pin 29) pins. As delivered, **SB21** ties `VREFP_MCU` to `VDD_MCU`.
**SB21 was removed by the user** (2026-12-08) on the board tested in §18.5: ST-LINK
`0021002C3335511133363834`, MCU UID / USB serial `363733353434510E0030005A`. The board used
for §15–§17 (USB serial `363733353434510F002B002F`, ST-LINK `0048004C3335511233363834`) is
**not known to be modified**: do not run VREFBUF firmware on it before SB21 is removed. Unchanged: SB6 (`VREFP_MCU` to the external
`VREFP` net) not fitted, must stay open; C12 100 nF + C13 1 µF on VREF+ (1.1 µF); SB25 ties
VREF− to AGND; SB22 ties VDDA to VDD_MCU.

**Never run firmware that enables VREFBUF with SB21 fitted** (the buffer would drive against
VDD). Firmware without VREFBUF on a board without SB21 leaves VREF+ undriven (pulled down by
VREFBUF in its reset state): ADC values are meaningless.

### 18.2 Configuration and code

| Area | Change | How |
|---|---|---|
| CubeMX2 | VREFBUF enabled; `basic/mode` = `INT_VOLTAGE_REF`, `basic/voltage_scale` = `2_9V` (allowed: 2_9V, 2_5V, 2_048V, 1_8V; modes EXT_VOLTAGE_REF, INT_VOLTAGE_REF, HOLD) [MX2] | CubeMX2 CLI (`peripherals enable --peripheral VREFBUF`, `sw-config set-parameter-value`, `project save`) |
| Generated | `generated/hal/mx_vrefbuf.c/.h` (`mx_vrefbuf_init()`: clock on, `HAL_VREFBUF_SetConfig()`), call in `mx_system_init()` after `mx_dts_init()`, VREFBUF module in `stm32g5xx_hal_conf.h`, CMake/component lists | `pwsh tools/regenerate.ps1` |
| `app/Src/adc_telemetry.c` | new first start-up step `STEP_VREFBUF_CHECK` (1; ADC steps renumbered 2..7): `HAL_VREFBUF_GetMode()` = internal, `LL_VREFBUF_IsVREFReady()` (through `HAL_VREFBUF_GetLLInstance()`; HAL2 has no ready getter), `HAL_VREFBUF_GetVoltageScale()` → nominal mV, `HAL_VREFBUF_GetTrimming()` for the header. Conversions use the nominal VREFBUF voltage; VREFINT only for `vref_chk_mv` | user code |

Why the start-up check: the generated `mx_vrefbuf_init()` discards the result of
`HAL_VREFBUF_SetConfig()`, which waits for VRR with a 1 ms timeout (`VREFBUF_TIMEOUT_VALUE`)
[src]. Without a ready reference the ADC is not started; the failure is counted in the debug
port `adc … sfail=<n>/1` and retried every second, USB and the other tasks keep running.
The factory trimming value of the selected scale is loaded automatically
(`stm32g5xx_hal_vrefbuf.c`, `HAL_VREFBUF_SetTrimming()` note) [src]; the firmware does not
change it.

Resource accounting (AGENTS.md §9.7): no DMA, no interrupt, no pins (VREF+ is a dedicated
pin), no buffers; 8 B static RAM in `adc_telemetry.c`. Blocking: the HAL VRR wait (≤ 1 ms tick
timeout, typ. 500 µs with 1.1 µF) once in `mx_system_init()` before the scheduler starts.
NVIC table (§15.5) unchanged.

Electrical limits, DS14920 Rev 1 §5.3.27 Table 82 "VREFBUF characteristics" (ST docs connector,
CLI call, PDF read with poppler `pdftotext`) [doc]:

| Parameter | VRS = 000 (2.9 V) | Note |
|---|---|---|
| VDDA, normal mode | **3.2 V min**, 3.3 V typ, 3.6 V max | other scales: 2.5 V → 2.8 V min; 2.048 V / 1.8 V → 2.5 V min |
| VDDA, degraded mode | 2.5–3.2 V: output VDDA − 150 mV … VDDA, not accurately maintained | no status flag |
| VREFBUF_OUT, 30 °C, 100 µA | 2.897 / 2.900 / 2.9045 V (characterization) | 2.5 V scale: 2.497 / 2.500 / 2.5045 V |
| Temperature coefficient | Tcoeff(VREFINT) + 100 ppm/°C max (−40…140 °C) | |
| Load capacitor | 0.5 / 1 / 1.5 µF, ESR ≤ 2 Ω | board: C12 + C13 = 1.1 µF ✔ |
| Static load | ≤ 7 mA | ADC only here |
| Start-up | 500 µs typ. at 1 µF (650 typ / 800 max at 1.5 µF) | HAL VRR timeout 1 ms tick ✔ |
| IDDA(VREFBUF) | 15 µA typ at no load | |

VDDA on this board ≈ 3.31 V (§15.7, VREFINT-derived while VREF+ = VDDA), so the margin to the
3.2 V minimum is only **≈ 110 mV**. Below 3.2 V the 2.9 V output degrades silently;
`vref_chk_mv` then falls below `vref_mv`. KNOWN_ISSUES #15.

Errata (ES0656 Rev 1 via Errata Hunter, native MCP [MCP-errata]): no VREFBUF erratum; ADC
2.6.1–2.6.5 unchanged (§15.2).

### 18.3 CSV format

```
# adc_telemetry: ADC1 12-bit, TIM15 1000 seq/s, mean of 100 seq per line; VREF+=VREFBUF 2900mV trim=<n>; VREFINT_CAL=1514@3300mV (check only) TS_CAL1=812@30C TS_CAL2=1101@140C cal_valid=1; DTS TIM26 10 Hz
t_ms,block,seq,vrefint_raw,vsense_raw,vddcore_raw,vref_mv,vref_chk_mv,vddcore_mv,t_adc_c,t_dts_c,dts_n,adc_ovr,dma_err,proc_ovr,restarts
```

| Column | Meaning |
|---|---|
| `vref_mv` | VREF+ used for every conversion: nominal VREFBUF voltage of the configured scale (2900) |
| `vref_chk_mv` (new) | plausibility check: VREF+ estimated from VREFINT and its factory calibration (`VREFINT_CAL × 3300 / vrefint_raw`), not used for any conversion. Expect ≈ `vref_mv`; a large deviation means a reference problem (degraded VREFBUF, SB21 refitted, VREFINT drift) |
| `vddcore_mv` | `vddcore_raw × vref_mv / 4095` |
| `t_adc_c` | sensor data rescaled to the calibration reference (`vsense_raw × vref_mv / 3300`), then TS_CAL1/TS_CAL2 line |

All other columns as in §15.4.

### 18.4 Build and memory

Build: 0 warnings (debug, release). A second regeneration left the working tree unchanged; clean
rebuilds were bit-identical (debug `94F32BB2…3FC64C`, release `28C912E2…12ECCD`).

| Build | Flash | RAM (static) |
|---|---|---|
| debug `-O0` | 98 736 B (18.8 %) | 54 420 B (47.5 %) |
| release `-Os` | 57 920 B (11.0 %) | 54 380 B (47.4 %) |

(+920 B / +392 B flash and +8 B RAM against §17: HAL VREFBUF driver, init and check.)

### 18.5 Hardware results (2026-12-08)

Board: NUCLEO-G564RE with SB21 removed (§18.1), ST-LINK target voltage 3.29 V (cubeprog), Windows
11, PySerial 3.5. Images: debug `94F32BB2…3FC64C`, release `28C912E2…12ECCD` (§18.4), programmed
with cubeprog (`program_stm32`, verify, `reset: auto`). The user accepted the 2.9 V scale with
its 3.2 V VDDA minimum and ≈ 110 mV margin (2026-12-08, KNOWN_ISSUES #15).

| Check | Debug image (60 s, 602 lines) | Release image (60 s, 601 lines) |
|---|---|---|
| VREFBUF start-up / ready | `adc … run=1 sfail=0/0`: STEP_VREFBUF_CHECK passed (internal mode, VRR set, scale 2.9 V); header `VREF+=VREFBUF 2900mV trim=28` | same, after the reset by programming |
| `vref_chk_mv` (VREFINT-derived VREF+) | 2911.9 mV mean (2910.9…2912.8, sd 0.38) → +0.41 % vs 2900 | 2910.9 mV mean (2910.5…2911.5, sd 0.22) → +0.38 % |
| `vddcore_mv` | 1364.2 mV (1361.4…1368.1) | 1364.7 mV (1363.5…1366.2) |
| `t_adc_c` / `t_dts_c` | 33.19 / 32.81 °C, difference mean +0.37 °C (−0.23…+1.37) | 32.78 / 32.04 °C, mean +0.74 °C (−0.29…+0.89) |
| ADC timing | `t_ms` step 100 ms, block step 1, seq step 100, no gaps; `per=100..100 lat=0`; DTS `per=100..100` | same |
| Errors | `adc_ovr dma_err proc_ovr restarts` = 0; `ovr dmaerr povr to rst derr` = 0 | same |
| Heartbeat | `miss=0 late=0ms`, line spacing 4957…5003 ms | `miss=0 late=0ms`, 4952…5004 ms |
| USB | `usb inc=0 rec=0`, both ports `to=0 err=0 fault=0` | same |
| USB identity (`tools/usb_ports.py`, exit 0) | `Spectral Labs` / `STM32G5 Telemetry`, serial `363733353434510E0030005A` (this board's UID), COM10 interface 0 debug "NUCLEO-G564RE Debug Log", COM9 interface 2 data "NUCLEO-G564RE ADC Telemetry", `strings` = `usb` | same |

Minimum free stack (bytes): debug: heartbeat 468, usb_log_tx 1 376, usb_data_tx 1 380, usb_mgr
744, adc_tlm 612; release: 500, 1 528, 1 532, 868, 748. FreeRTOS heap `rtos=15400/15400`.

Assessment:

- `vref_chk_mv` agrees with the 2.9 V reference within 0.4 %; the deviation is the combined
  tolerance of VREFINT and its calibration, VREFBUF (2.897…2.9045 V) and the ADC. It would rise
  to ≈ 3300 mV with SB21 fitted and fall below 2900 mV in VREFBUF degraded mode.
- VDDCORE ≈ 1.364 V is plausible for the core regulator output (1.358 V on the other board with
  VREF+ = VDDA, §15.7).
- Analog and digital temperatures agree within 1.4 °C; the DTS reports whole degrees.
- The stack minima of the USB TX tasks are 32 B lower than in §17 (longer CSV header, different
  board); margins remain ≥ 1.3 KiB.
- Not tested on hardware: the start-up failure path (it would need SB21 refitted, which must not
  be combined with VREFBUF firmware); covered by code review only. Different board than §15–§17,
  so absolute values (UID, COM10/COM9, VREFINT_CAL 1523, TS_CAL 815/1103) differ.

## 19. Tool-bundle update (2026-12-08)

User decision: update the project's tool bundles (test project). STM32Cube Agentic AI contexts
were already at the newest online versions (`cube bundle list-online`, `machine-bootstrap
--dry-run`: no update; `doctor`: all ready, VS Code extensions present).

| Bundle (project lock `.settings/bundles.store.json`) | Before | After | Note |
|---|---|---|---|
| `cmake` | 4.0.1+st.3 | **4.4.3+st.1** | `cube bundle install --project` (per-bundle update; `cube bundle update --project <bundles>` refuses partial updates) |
| `ninja` | 1.13.1+st.1 | **1.13.2+st.1** | same |
| `st-arm-clangd` | 19.1.2+st.3 | **23.1.0+st.3** | editor only, no build effect |
| `gnu-tools-for-stm32` | 14.3.1+st.2 | 14.3.1+st.2 (**held**) | 15.3.1+st.1 is online, but the CubeMX2 1.2.0 generated `CMakePresets.json` selects `GCC.14.3.1.cmake` (bundle `gnu-tools-for-stm32-14_3_1-description`); switch only with a CubeMX2 version that generates for GCC 15 |
| `node`, `programmer`, `stlink-gdbserver`, `stm32cubemx-application` | 24.22.1, 2.24.0, 7.14.0, 1.2.0 | unchanged | already newest online |

Verification: `cube cmake --version` 4.4.3, `cube ninja --version` 1.13.2; `--fresh` configure of
both presets (compiler identification GNU 14.3.1), clean builds with 0 warnings; ELFs
**bit-identical** to v0.4.0 (debug `94F32BB2…3FC64C`, release `28C912E2…12ECCD`), so no hardware
retest is needed. CubeMX2 does not track `bundles.store.json` (`exported-files.json`), so
regeneration does not revert the pins.
