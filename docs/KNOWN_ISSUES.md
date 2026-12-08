# Known issues

Status as of 2026-11-30 (commit after `981784c`). Severity: **P** = must be resolved before
production use of this implementation; **E** = acceptable for this controlled Nucleo experiment;
**I** = informational.

| # | Issue | Severity | Status |
|---|---|---|---|
| 1 | USBX CDC ACM write: disconnect race inside `ux_device_class_cdc_acm_write()` | **P** | open, mitigated partially |
| 2 | USBX/STM32 DCD cannot resynchronize an IN endpoint after a write timeout | **P** | workaround: latched fault per port; automatic USBX device-subsystem restart when every port is latched (2026-12-04) |
| 3 | Host-halted IN endpoint: USBX waits without timeout | E | open (TX task only) |
| 4 | USB errata ES0656 §2.18.1: HAL2 RX-count delay likely shorter than 800 ns | **P** | needs hardware measurement |
| 5 | Board manual UM3659 not retrieved: VCP solder bridges, Type-C CC/VBUS, HSE fit unverified | E | open |
| 6 | newlib-nano `vsnprintf()`: thread safety not verifiable from sources; float formatting uses the newlib heap | E | mitigated: mutex, 4 KiB heap, content check |
| 7 | `.settings/exported-files.json` timestamp changes when CubeMX2 rewrites a file | I | accepted |
| 8 | DebugMCP endpoint is unauthenticated (loopback only) | I | accepted, see AGENTS.md §10 |
| 9 | Two CDC ACM ports share one USB device stack (since 2026-12-03) | E | by design; see below |
| 10 | DTS calibration clock 1.10 MHz with PCLK 140 MHz: RM0514 requires < 1 MHz | E | **accepted** for this experimental project (2026-12-06); specification violation retained and documented (§10) |
| 11 | `stm32g5xx_ll_adc.h`: `LL_ADC_TEMPSENSOR_CAL2_TEMP` = 110 °C, datasheet says 140 °C | E | worked around in `adc_telemetry.c`; report to ST |
| 12 | Generated DMA node in undefined linker section `non_cacheable_area` (orphan) | I | harmless, see §12 |
| 13 | USB VID/PID 0x1209:0x0001 is the pid.codes test PID: in-house testing only, not unique | **P** | approved 2026-12-07 for private in-house development; replace before any device leaves the lab (§13) |
| 14 | Windows composite-device identification: generic COM friendly names, PySerial gaps | I | worked around by `tools/usb_ports.py` (reads the USB strings through the hub, §14) |
| 15 | VREFBUF 2.9 V needs VDDA ≥ 3.2 V (DS14920): margin ≈ 110 mV on this board, degraded mode is silent; generated init ignores the VRR timeout | **E** | start-up check in `adc_telemetry.c`, `vref_chk_mv` column (§15) |

**#9 details.** Issues #1–#3 apply to each port separately: a write timeout latches the fault of
that port only (transfer semaphores are per endpoint, the write mutex per CDC instance; from the
USBX sources, to be confirmed by hardware test 9 in usb-transmission-architecture.md). A bus reset
or cable disconnect deactivates both ports at once, so both TX tasks are exposed to the disconnect
race (#1). A real recovery from #2 (restarting the USBX device stack) would drop both ports. The
device descriptor changed (4 interfaces) with the same VID/PID 0x0483/0x5710: if Windows shows a
stale device or wrong COM ports, remove the device in Device Manager and re-plug.

---

## 1. Disconnect race in `ux_device_class_cdc_acm_write()` (P)

**Where:** `middleware/usbx/common/usbx_device_classes/src/ux_device_class_cdc_acm_write.c`
(USBX 6.5.1, vendor code, not modified).

**Mechanism:** the function checks `device->ux_slave_device_state == UX_DEVICE_CONFIGURED`
(line 103), then reads `cdc_acm->ux_slave_class_cdc_acm_interface->ux_slave_interface_first_endpoint`
(lines 117–120) and dereferences it. A bus reset or disconnect is handled in the **USB ISR**
(`HAL_PCD_ResetCallback` / `HAL_PCD_DisconnectCallback` → `_ux_device_stack_disconnect()` →
`_ux_device_stack_interface_delete()`), which sets `ux_slave_interface_first_endpoint = UX_NULL`.
If that ISR runs in the few instructions between the state check and the endpoint read, the
TX task dereferences a NULL endpoint → HardFault.

**Mitigation in app code:** the TX task snapshots the instance and performs the non-blocking
ioctls (`SET_WRITE_TIMEOUT`, `GET_LINE_STATE`) inside `taskENTER_CRITICAL()`, which masks the USB
interrupt (priority 6 ≥ syscall ceiling 5); the deactivate hook clears the instance under the
same lock. The write itself cannot run in a critical section (it blocks), so the window inside
USBX remains.

**Exposure:** only during USB disconnect/bus reset while a log message is being written; window
of a few tens of CPU cycles per write.

**Resolution before production:** one of (a) a USBX/ST DCD fix that re-validates the endpoint
under `UX_DISABLE`, reported upstream to `STMicroelectronics/stm32_mw_usbx`; (b) a write path that
does not dereference class state after a disconnect (e.g. vendor fix or a different class API);
(c) masking the USB interrupt across the non-blocking prologue, which requires vendor support.
**Hardware test:** repeated cable unplug/replug and host port close/open during heavy logging.

## 2. No resynchronization after a write timeout (P, latched-fault workaround)

**Mechanism:** `_ux_dcd_stm32_transfer_request()` returns on `UX_SEMAPHORE_ERROR` (timeout) without
aborting the hardware transfer (`ux_dcd_stm32_transfer_request.c:116`). The IN endpoint stays armed
with the transfer `PENDING`. A later completion (`HAL_PCD_DataInStageCallback`) or
`IOCTL_ABORT_PIPE` (`_ux_device_stack_transfer_abort`) gives the binary transfer semaphore
**unconditionally**, with no waiter. The semaphore is created once in `ux_device_stack_initialize()`
and only deleted in `ux_device_stack_uninitialize()`, so the stale token survives deactivation and
reactivation; every later write would return immediately while its own transfer is still pending,
and overwrite the endpoint buffer that the ISR is still transmitting from.
Upstream: eclipse-threadx/usbx#165 ("STM32 Controller does not abort receive request after
timeout", device side, same root cause), closed 2025-03-26 **without fix** (STM32 DCD moved to
`STMicroelectronics/stm32_mw_usbx`).

**Workaround (approved):** the first write timeout latches `usb_log_stats_t.fault`; no further
USBX write is issued until MCU reset. Messages are dropped and counted (`dropped_fault`). The
heartbeat and other tasks are unaffected. Disconnect/bus-reset errors (`UX_TRANSFER_BUS_RESET`,
`UX_TRANSFER_NOT_READY`, `UX_CONFIGURATION_HANDLE_UNKNOWN`) do not latch: USBX aborts those
transfers while the TX task is waiting, which consumes the semaphore.

**Resolution before production:** a fixed STM32 DCD (abort on timeout, waiter-aware semaphore
put), or a verified full USBX device-stack restart (`app_usbx_device_deinit()` +
`ux_device_stack_uninitialize()` + re-initialization, which recreates the semaphores) — to be
designed and tested on hardware.

## 3. Host-halted IN endpoint (E)

`_ux_device_stack_transfer_request()` loops `while (endpoint_state == UX_ENDPOINT_HALTED)
_ux_utility_delay_ms(100)` without a timeout. Scheduler-friendly (`vTaskDelay`), but the TX task
stays there until the host clears the halt or the device is reset/disconnected (the endpoint state
is cleared on interface deletion; the following transfer then times out and latches issue 2).
Only the dedicated TX task can be affected.

## 4. USB errata ES0656 §2.18.1 (P)

The CTR interrupt may fire before the last USB SRAM access of an OUT transfer completes; software
must wait 800 ns (224 cycles at 280 MHz) before reading the buffer. HAL2 2.0.0 inserts
`USB_DRD_RX_PMA_CNT` (default 10) volatile loop iterations in `USB_DRD_GET_EP_RX_CNT()` /
`…DBUF0_CNT()` / `…DBUF1_CNT()` (`stm32g5xx_usb_drd_core.c:1714/1734/1754`).
Compiled loop (this project): 6 instructions per iteration in both builds (debug: `ldr subs str
ldr cmp bne`; release `-Os`: `str ldr cbnz ldr subs b.n`), ≈ 8–10 cycles → **≈ 80–100 cycles
≈ 0.3 µs** for 10 iterations. Interrupt entry and HAL dispatch before the read add an estimated
50–150 cycles: the 800 ns margin is **not demonstrated**. OUT transfers are only used for host →
device data (not yet used by the application).

**Proposed regeneration-safe fix (not applied):** `USB_DRD_RX_PMA_CNT=<N>` in the
`target_compile_definitions` user stub of the top-level `CMakeLists.txt` (the HAL header uses
`#ifndef`). N ≈ 30 gives ≥ 240 loop cycles alone; confirm with a DWT cycle-count measurement on
hardware (requires authorization to connect).

## 5. Board documentation (E)

UM3659 (NUCLEO-G564RE user manual) could not be downloaded (st.com timeouts) and is not indexed
by Sidekick. Unverified: VCP solder bridges (PA2/PA3 labels are verified from the board pack),
USB Type-C CC termination and VBUS for the user connector, HSE (24 MHz per DB2196) fit.
Check before the first USB hardware test.

## 6. newlib-nano `vsnprintf()` reentrancy and float formatting heap (E)

`configUSE_NEWLIB_REENTRANT = 0`: all tasks share `_impure_ptr`. Symbol analysis of the bundle's
`libc_nano.a` shows `vsnprintf` → `_svfprintf_r` (references `_malloc_r/_realloc_r`, used by newlib
for growable string buffers) and, since 2026-11-30, `_printf_float` (linked with
`-u _printf_float`) → `_dtoa_r`, which references `malloc` and `__assert_func`. Library sources are
not installed, so this is not fully verifiable.

Mitigations:
- `usb_log_printf()` serializes `vsnprintf()` with a FreeRTOS mutex; `usb_log_newlib_heap_used()`
  calls `mallinfo()` under the same mutex. No other code uses newlib `malloc` or stdio (AGENTS.md §9.5).
- newlib heap = linker `HEAP_SIZE` (generated `_sbrk()` stops at `__stack − STACK_SIZE`, directly
  after `.heap`), raised from 512 B to **4 KiB**. Big-number buffers for extreme values (`1e300`,
  denormals) are estimated at several hundred bytes to ~2–3 KiB and are cached by newlib (never
  returned to `_sbrk`). If the heap is exhausted, newlib's `dtoa` asserts → `abort()` → endless
  loop in the calling task (CPU-blocking at that task's priority).
- The heartbeat reports `libc=<bytes>` (`mallinfo().arena`, high-water mark).
- `tools/apply_generated_patches.py` fails (exit 2) if `HEAP_SIZE = 0x1000;` disappears from the
  linker script (CubeMX2 overwrites hand-edited RTE files when their generated content changes).

**Hardware test:** log `%f`/`%e`/`%g` of `1e300`, `-1e-300`, `5e-324`, `NAN`, `INFINITY`, `0.1`;
verify output and that `libc` stays well below 4096.

## 7. `exported-files.json` timestamp (I)

When CubeMX2 rewrites any file (for example the deleted-and-regenerated patched file in the
regeneration test), it updates `"timestamp"` in `.settings/exported-files.json`. No other
nondeterministic content was observed; an unchanged regeneration produces no diff.

## 8. DebugMCP (I)

Unauthenticated loopback HTTP endpoint with `evaluate_expression` / `start_debugging`; keep
`debugmcp.bindHost` on loopback. Its tools count as target access (AGENTS.md §5).

**#9 hardware result (2026-12-04).** Unplugging the USB cable while a port is transmitting latches
the write-timeout fault on that port (both ports in practice), because the device sees no
disconnect, only a missing host, until the 100 ms timeout. Logging on that port then stays off
until MCU reset. With no transfer in flight (ports closed) an unplug is harmless. The firmware
does not crash, reset or leak memory in either case. Fixing this needs the resynchronization
of #2 (or a USBX device-stack restart), not just VBUS detection.

**#2/#9 update (2026-12-04).** Automatic recovery: when every port has latched its write-timeout
fault, the USBX device subsystem is restarted (usb-transmission-architecture.md §6); this
covers the cable pull during transmission (5 of 5 recoveries on hardware). A single latched
port still needs the other port to latch too, or an MCU reset: e.g. a cable pull while only one
port is transmitting, or a reconnect before the idle port's next write.

## 10. DTS calibration clock above 1 MHz (E)

RM0514 Rev 1 §27.3.6 and the `DTS_CFGR1.HSREF_CLK_DIV` description (Sidekick KB, native MCP):
during the calibration that starts every measurement, the counter clock must be below 1 MHz;
with PCLK as reference the DTS prescaler divides by at most 127. PCLK1 is 140 MHz here
(SYSCLK 280 MHz, APB1 /2), so the best possible value is 140 MHz / 127 = **1.10 MHz**.
CubeMX2 defaulted to division 1 (no divider, 140 MHz); ST's own example
`dts/get_temperature_trigger_hw_it` for NUCLEO-G564RE (eSW 12967, STM32CubeG5 `55256c5`) also
uses division 1 at PCLK1 140 MHz. This project sets 127 via CubeMX2 (closest to the requirement
without touching the system clocks).

**Decision 2026-12-06 (user):** the ~1.10 MHz calibration clock is accepted for this
experimental project; the APB clock configuration stays unchanged and the violation stays
documented here. Revisit before any production use.

Observed on hardware: DTS 33 °C versus the calibrated analog sensor 32.4–32.9 °C (difference
−0.2 to −0.6 °C), within the DTS total error of −7 to +2 °C (DS14920). The effect of the 10 %
excess is not quantified. Options that meet the requirement, not implemented (need a decision):
(a) LSE as DTS reference (needs LSE enabled; board fit to verify, UM3659 not retrieved), or
(b) PCLK1 ≤ 127 MHz (APB1 /4 = 70 MHz; affects every APB1 peripheral and timer clock).

## 11. TS_CAL2 temperature in the LL header (E)

DS14920 Rev 1 Table 77: TS_CAL2 is acquired at **140 °C** (TS_CAL1 at 30 °C, VDDA 3.3 V). The
installed `stm32g5xx_ll_adc.h` (HAL2 2.0.0) defines `LL_ADC_TEMPSENSOR_CAL2_TEMP` = 110 °C, so
`LL_ADC_CALC_TEMPERATURE()` would overestimate the slope span. The board confirms the datasheet:
TS_CAL1 = 812, TS_CAL2 = 1101, i.e. 289 LSB = 2.12 mV/°C over 110 °C (typ 2 mV/°C); with 110 °C it
would be 2.9 mV/°C. `adc_telemetry.c` uses its own 30/140 °C constants and does not call
`LL_ADC_CALC_TEMPERATURE()`; the vendor header is not modified. At room temperature the two
choices differ by about 0.8 °C (32.8 °C versus 32.0 °C), more at higher temperatures. Report to ST.

## 12. Generated DMA node in an undefined section (I)

CubeMX2 1.2.0 declares the ADC DMA linked-list node in `generated/hal/mx_adc1.c` with
`__attribute__((section("non_cacheable_area")))`. The project linker script
(`user_modifiable/Device/STM32G564RET3/stm32g564xe_flash.ld`) defines no such output section, so
GNU ld places the 36-byte orphan between `.data` and `.bss` in SRAM, with a 36-byte unused load
image in flash, outside the start-up copy and zero ranges. No warning is emitted. The node is
fully written by `HAL_DMA_SetConfigPeriphLinkedListCircularXfer()` before use, and DCACHE is
disabled, so the behaviour is correct. If DCACHE is enabled later, a real non-cacheable region
(linker section plus MPU region) is required; that is an RTE linker-script change to record in
MANUAL_STEPS.md.

## 13. Development VID/PID (P)

CubeMX2 USBX `usbd_vid`/`usbd_pid` = 0x1209/0x0001, the pid.codes "Test PID": "Anyone may assign
it to their device while they're testing in-house, but it MUST NOT be used on any device that
will be redistributed, sold, or manufactured" (https://pid.codes/1209/0001/). Other devices may
use the same ID, so host software must select the device by serial number and interface, not
by VID/PID alone. Replacement options and sources: [usb-device-identity.md](usb-device-identity.md)
§3. Only the two CubeMX2 parameters change. The user approved this ID for private in-house
development on 2026-12-07.

## 14. Windows composite-device identification (I)

Observed with the inbox usbccgp/usbser drivers (Windows 11) and PySerial 3.5: every port is named
`USB Serial Device (COMn)`; the interface string is only the bus-reported description; the
function instance IDs do not contain the serial number (only the parent does); PySerial reports
`manufacturer` = `Microsoft`, `product`/`interface` = `None`, and no `location` for interface 0;
COM numbers belong to the VID/PID/serial instance (COM4/COM5 → COM6/COM7 after the VID/PID/serial
change; the old instances remain as non-present devices); `DEVPKEY_Device_Manufacturer` is the
INF provider. Since 2026-12-07 `tools/usb_ports.py` reads the real manufacturer and product strings
from the device descriptors through the parent hub. Details and the host-side workaround
(`tools/usb_ports.py`): [usb-device-identity.md](usb-device-identity.md) §4.

## 15. VREFBUF 2.9 V limits and generated initialization (E)

- DS14920 Rev 1 Table 82 (PDF from the ST docs connector, read with poppler `pdftotext`): the
  2.9 V scale needs **VDDA ≥ 3.2 V** (typ 3.3 V). VDDA on this board ≈ 3.31 V, margin ≈ 110 mV.
  Between 2.5 V and 3.2 V VREFBUF runs in degraded mode (output VDDA − 150 mV … VDDA, not
  accurately maintained) without any status flag; `vref_chk_mv` then falls below `vref_mv`.
  **Accepted by the user on 2026-12-08** for this experimental platform (hardware test:
  `vref_chk_mv` 2911 mV, baseline-configuration.md §18.5). The 2.5 V scale (VDDA ≥ 2.8 V,
  margin ≈ 0.5 V) remains the robust alternative (one CubeMX2 parameter).
- The generated `mx_vrefbuf_init()` ignores the `HAL_VREFBUF_SetConfig()` result (VRR timeout).
  `adc_telemetry.c` checks mode, VRR and scale before starting the ADC
  ([baseline-configuration.md](baseline-configuration.md) §18.2). Report to ST as a CubeMX2
  generation issue.
