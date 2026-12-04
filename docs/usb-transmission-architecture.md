# USB CDC ACM transmission architecture

Implementation: `app/Src/usb_log.c`, `app/Src/heartbeat.c`, `app/Src/app_main.c`,
`app/Src/clock_recovery.c`. Installed stack: USBX 6.5.1 (pack 2.2.0, FreeRTOS port),
HAL2 `stm32g5xx_hal_drivers` 2.0.0, FreeRTOS 11.3.1.

## 1. Verified call chain (installed sources)

```
usb_log TX task
 └ ux_device_class_cdc_acm_write()                 usbx_device_classes/src/ux_device_class_cdc_acm_write.c
    ├ device state check (UX_DEVICE_CONFIGURED)
    ├ _ux_device_mutex_on()  → xSemaphoreTakeRecursive(portMAX_DELAY)   ports/freertos
    ├ memcpy caller data → endpoint buffer (≤ UX_SLAVE_REQUEST_DATA_MAX_LENGTH = 2048)
    └ _ux_device_stack_transfer_request()          core/src/ux_device_stack_transfer_request.c
       ├ UX_DISABLE/UX_RESTORE (PRIMASK) around a state check only
       ├ while (endpoint HALTED) _ux_utility_delay_ms(100) → vTaskDelay      (known issue 3)
       └ _ux_dcd_stm32_transfer_request()          interfaces/usbx_stm32_device_controllers
          ├ HAL_PCD_SetEndpointTransmit()          arms the endpoint, copies ≤ 64 B to PMA, returns
          └ _ux_utility_semaphore_get(sem, timeout) → xSemaphoreTake(sem, ticks)
USB IRQ (priority 6)
 └ HAL_PCD_IRQHandler → PCD_DRD_EP_ISR_Handler     continues multi-packet IN transfers in the ISR
    └ HAL_PCD_DataInStageCallback()                 (USBX DCD) status = COMPLETED
       └ _ux_utility_semaphore_put() → xSemaphoreGiveFromISR + portYIELD_FROM_ISR
```

Result: the write **suspends only the calling task** on a FreeRTOS semaphore; the CPU runs other
tasks meanwhile. No polling loop in the transfer path. Critical sections are short and bounded
(PRIMASK state check, `taskENTER_CRITICAL` around a counter). USB_DRD_FS has no DMA; the CPU copies
≤ 64-byte packets to the PMA in the ISR (`USB_DRD_WritePMA`).

## 2. Findings that shaped the design

| Finding | Evidence | Consequence |
|---|---|---|
| Device bulk endpoints default to `UX_WAIT_FOREVER`; `UX_NON_CONTROL_TRANSFER_TIMEOUT` unused on device side | `ux_device_stack_interface_set.c:248`, `…alternate_setting_set.c:330` | timeout set with `UX_SLAVE_CLASS_CDC_ACM_IOCTL_SET_WRITE_TIMEOUT` **before every write** (USBX resets it on (re)configuration / SET_INTERFACE) |
| `UX_PERIODIC_RATE` 100 vs FreeRTOS 1000 Hz; `UX_MS_TO_TICK()` → raw ticks | `ports/freertos/inc/ux_port.h:136`, `ux_api.h:168` | CubeMX2 `ux_periodic_rate` = 1000; `_Static_assert` in `usb_log.c` |
| Caller buffer not referenced after return | data copied into the endpoint buffer (`…cdc_acm_write.c:218`) | message buffer reused immediately |
| Timed-out IN transfer stays armed; stale semaphore tokens after completion/abort; semaphores persist across reconnection | `ux_dcd_stm32_transfer_request.c:116`, `ux_device_stack_transfer_abort.c`, `ux_device_stack_initialize.c:383`; upstream usbx#165 | **latched fault** after the first timeout (KNOWN_ISSUES #2) |
| Deactivate (bus reset/disconnect, USB ISR) aborts pending transfers with `UX_TRANSFER_BUS_RESET` and wakes the waiter | `ux_device_class_cdc_acm_deactivate.c` | disconnect errors do not latch; instance cleared in the deactivate hook |
| DTR available via public ioctl; `ParameterChange` callback also fires on `SET_CONTROL_LINE_STATE` | `ux_device_class_cdc_acm_ioctl.c:118`, `…control_request.c:118` | DTR gating via `IOCTL_GET_LINE_STATE`; no extra generated-file patch |
| Activate/deactivate callbacks are generated non-weak stubs | `generated/middleware/mx_usbx_device_cdc_acm.c` | approved forwarding patch (`tools/apply_generated_patches.py`) |

## 3. Design

Since 2026-12-03 the device has **two CDC ACM functions** with the same design applied per port
(`usb_log_port_t`): debug log port (interfaces 0/1, endpoints 0x81/0x01/0x82) and data port
(interfaces 2/3, endpoints 0x83/0x03/0x84). Each port has its own queue, TX task, instance pointer,
DTR gate, counters and latched fault; only the newlib formatting mutex is shared. The USBX device
initialization is app-owned (`app/Src/usb_device.c`, [MANUAL_STEPS.md](MANUAL_STEPS.md)).

```
app tasks ──usb_log_printf()──────────────────► debug queue 16 × 256 B ──► usb_log_tx  (prio 1) ─┐
app tasks ──usb_log_port_printf(DATA, …)──────► data queue   8 × 256 B ──► usb_data_tx (prio 1) ─┤
   (never wait for space or USB;                 (xQueueSend(..., 0),        ux_device_class_cdc_acm_write()
    vsnprintf under one shared mutex)             drop + count when full)    on that port's instance,
                                                                             100 ms timeout, DTR gated
USB ISR ── CDC ACM activate/deactivate (callbacks registered per port in usb_device.c)
        ──► usb_log_port_cdc_(de)activated(port, …): instance pointer under lock
heartbeat task (prio 3) ── LED 500 ms, debug diagnostics every 5 s, data-port test line every 1 s
```

| Item | Value |
|---|---|
| Queue | debug 16 × 256 B (4 KiB), data 8 × 256 B (2 KiB); 1 B length + 255 B text, static (`xQueueCreateStatic`) |
| Cut messages | longer than 255 B: cut, `truncated` counted; a format ending in CR LF keeps its CR LF |
| Submission | `xQueueSend(…, 0)` — never waits; full queue → `dropped_queue_full`; ISR context → `dropped_invalid` |
| Formatting | `vsnprintf()` into a caller-local buffer under a static FreeRTOS mutex; truncation counted; `%f %e %g` supported (`-u _printf_float`, newlib heap 4 KiB, KNOWN_ISSUES #6) |
| TX task | priority 1 (lowest application priority), static stack 512 words, blocks on `xQueueReceive(portMAX_DELAY)` |
| Per message | critical section (USB IRQ masked): snapshot instance, `SET_WRITE_TIMEOUT` (100 ticks = 100 ms), `GET_LINE_STATE`; drop if inactive or DTR = 0 |
| Write | `ux_device_class_cdc_acm_write()`; success → `sent`/`sent_bytes`; short → `partial`; `UX_SEMAPHORE_ERROR` → `timeouts` + **latched fault**; other errors → `tx_errors` |
| Fault | no further USBX write until reset; messages dropped (`dropped_fault`) |
| Heartbeat | priority 3, static stack 384 words; `max_late_ms`, `missed`; independent of USB |
| CRS | `post_system_init_hook()`: `HAL_CRS_StartSync()` + `HAL_CRS_EnableAutoTrimming()` (USB SOF) |

### Task and interrupt priorities

| Context | Priority | Notes |
|---|---|---|
| USB_DRD_FS IRQ | NVIC 6 | USBX DCD; FreeRTOS FromISR calls (≥ 5) |
| EXTI13 IRQ (button) | NVIC 10 | not used by the application yet |
| TIM6 IRQ (HAL tick) | NVIC 15 | no FreeRTOS calls |
| SysTick / PendSV | NVIC 15 | FreeRTOS kernel |
| heartbeat | task 3 | |
| usb_start | task 2 | `app/Src/usb_device.c`: `ux_dcd_stm32_initialize()`, then deletes itself (replaces the generated USBX device thread, task 10) |
| FreeRTOS timer task | task 2 | |
| usb_log_tx, usb_data_tx | task 1 | one TX task per CDC ACM port |
| idle | task 0 | |

## 4. Hardware acceptance tests (to run after authorization to program the board)

1. Enumeration: device appears as a CDC ACM COM port; diagnostics every 5 s once a terminal opens the
   port (DTR = 1); none while closed (`nr` counter rises).
2. Stall: open the port in a program that never reads (or suspend reading); verify the LED keeps
   1 Hz, `hb miss=0`, `late` ≤ 1–2 ms, then the first write timeout latches `fault=1` and later lines
   are dropped (`flt` rises; verify on a debugger or after reset).
3. Disconnect/reconnect during logging (×100): no HardFault (KNOWN_ISSUES #1), `act`/`deact` counts,
   `err` increments without latching.
4. Queue overflow: burst logging from a test task; `drop q` increments, other tasks unaffected.
5. CRS: verify CRS `SYNCOK` flags/trim value change after enumeration (debugger, CRS registers).
6. Errata 2.18.1: DWT cycle count from CTR entry to `USB_DRD_ReadPMA()` in the release build.
7. Float formatting: log `%f`/`%e`/`%g` of `1e300`, `-1e-300`, `5e-324`, `NAN`, `INFINITY`, `0.1`
   from two tasks concurrently; verify output and that the heartbeat's `libc=` stays well below 4096.
8. Dual CDC enumeration: two COM ports appear (interfaces 0/1 and 2/3); the debug port shows the
   heartbeat diagnostics, the data port shows `test seq=<n> t=<ms>` once per second with no gaps;
   `data … act=1` on the debug port. Closing the data port raises only the data port's `nr`.
9. Port independence: stall the data port (open, never read) until it latches `fault=1`; the debug
   port keeps logging and the heartbeat keeps `miss=0`. Repeat with the debug port stalled (read the
   data port's counters with the debugger).
10. Resources: after enumeration, the heartbeat `rtos=` minimum-ever-free (FreeRTOS heap) and the
    USBX pool (debugger: `_ux_system->ux_system_memory_byte_pool[0]->ux_byte_pool_available`,
    pool 10 240 B) leave headroom.

## 5. Hardware test results

### Test 2, stall: PASSED (2026-11-30)

Setup: NUCLEO-G564RE, debug build plus a throwaway test task (priority 2, one ~130-byte line
every 10 ms, about 12 KB/s) kept on local branch `scratch/stall-test` and never merged. Host side: a
script opened COM4 with DTR asserted and never read it. Counters were read with the target paused
under the debugger, then execution was resumed.

| Counter | Value |
|---|---|
| `sent` | 98 (about 12 KB went out before Windows stopped draining) |
| `timeouts` / `fault` | 1 / true: the first 100 ms write timeout latched the fault |
| `dropped_fault` | 3597 (later messages dropped cleanly) |
| `dropped_queue_full` | 0 (the latch stopped the TX task before the 32-slot queue filled) |
| heartbeat | 155 ticks, `missed` 0, `max_late_ms` 0 |
| test task | 7794 attempts in about 78 s (about 100/s), none blocked |

Conclusion: a stalled host does not block the heartbeat or the producers, and the latched-fault
policy behaves as designed. Not covered: disconnect/reconnect (test 3), queue overflow without a
fault latch (test 4), CRS, errata timing, float formatting (tests 5 to 7).

Notes: the first run after a re-flash showed only `dropped_not_ready`, because no host had the port
open (DTR low); the stall needs a host that opens the port and then stops reading. Tested image
was the throwaway build, not the `main` firmware (the `main` image was restored afterwards,
SHA-256 `4E5057FA…8899`).

### Tests 8 and 10, dual CDC enumeration and resources: PASSED (2026-12-03)

Image: debug build of branch `feature/dual-cdc` plus stack-overflow checking (method 2) and
stack high-water diagnostics, ELF SHA-256 `365051B8…2BD224`. Host: Windows, ports opened by a
script with DTR asserted.

- Enumeration: two `USB Serial Device` ports, COM4 = `VID_0483&PID_5710&MI_00` (debug port,
  interfaces 0/1) and COM5 = `…&MI_02` (data port, interfaces 2/3); ST-LINK VCP stays COM3.
- Debug port alone, data port alone, both together, and the data port closed/reopened twice
  while the debug port stayed open: the debug port delivered every 5-s diagnostic block while
  open; the data port delivered `test seq=43…65` without a gap across the whole open period
  (one line per second, host spacing 1.00 ± 0.06 s) and resumed at seq 71 after reopening
  (66–70 dropped while closed, counted as `nr`). Closing one port only raised that port's `nr`;
  no `act`/`deact` change (DTR only, no re-enumeration), `to=0`, `fault=0` on both ports.
- Heartbeat: `miss=0`, `late=0ms` over the whole run (t = 35…80 s).
- FreeRTOS heap (16 KiB): `rtos=15400/15400`, i.e. 984 B used (was 4 760 B with the generated
  USBX device thread).
- USBX pool (debugger): 9 816 B usable, 5 040 B free → 4 776 B used (49 %).
- Minimum free stack: heartbeat 624 of 1 536 B, usb_log_tx 1 420 of 2 048 B, usb_data_tx 1 416 of
  2 048 B, usb_start 756 of 1 024 B. `g_stack_overflow.count` = 0, `g_usb_device_start_status` = 0.

### Tests 9 and 3, port independence and cable disconnect (2026-12-04)

Same image (`365051B8…2BD224`), MCU reset between tests, counters read with the debugger.

- **Test 9a, data port stalled (PASSED):** COM5 open with DTR, never read; COM4 read. After
  507 lines (12 292 B waiting in the host buffer, about 8.5 min at 1 line/s) the data port timed
  out once and latched its fault (`data … to=1 fault=1`, later lines counted in `flt`). The debug
  port delivered all 103 diagnostic blocks at 5 s spacing (no gap > 5.3 s), `to=0 fault=0`.
  Heartbeat `miss=0 late=0ms` throughout, FreeRTOS heap 15 400 B free, stack margins unchanged.
- **Test 9b, debug port stalled (PASSED):** COM4 open with DTR, never read (12 321 B waiting);
  COM5 read for 6 min: `test seq=4…364`, 361 lines, no gap, no spacing > 1.3 s. Debugger: debug
  port `timeouts=1 fault=true dropped_fault=165`; data port `timeouts=0 fault=false sent=361`;
  heartbeat 750 ticks, `missed=0 max_late_ms=0`.
- **Test 3, cable (CN13) unplugged and replugged during transmission (no crash, both ports
  fault):** four unplugs in total over two runs. Every time: no crash, no reset (heartbeat ticks
  continuous, `missed=0`, `max_late_ms=0`), `g_stack_overflow.count=0`, re-enumeration as COM4/COM5
  with one deactivation + one activation per port per cycle, no leak (USBX pool 5 040 B free and
  FreeRTOS heap minimum 15 400 B, identical before and after). But both ports latched their fault
  at the first unplug (`timeouts=1`, `tx_errors=0`): the device does not detect the unplug as a
  disconnect (no VBUS sensing), so the write in flight times out after 100 ms and the timeout
  policy disables the port until MCU reset (KNOWN_ISSUES #2, #9).
- **Test 3b, cable unplugged and replugged with both ports closed (PASSED):** no transfer in
  flight, so no timeout: `fault=false` on both ports, one deactivation + one activation each; after
  reopening, both ports delivered (`test seq=41…52` without gap, diagnostics every 5 s).
- Memory leak check over all runs: USBX pool free 5 040 B and FreeRTOS heap 15 400 B / minimum
  15 400 B never changed. Minimum free stack: heartbeat 624 B, usb_log_tx 1 388 B, usb_data_tx
  1 416 B (of 2 048 B), usb_start 756 B (of 1 024 B).

## 6. USB subsystem recovery (2026-12-04)

A write timeout still latches a fault on that port only (KNOWN_ISSUES #2). When **every** port
has latched its fault, the `usb_mgr` task (`app/Src/usb_device.c`, the former one-shot start
task, same 256-word stack, priority 2) restarts the complete USBX device subsystem without an
MCU reset. Normal COM port closure never latches a fault (DTR gate: no write), so it never
triggers a restart.

- **Trigger:** a TX task that latches its fault calls the usb_log fault listener, which notifies
  `usb_mgr` (`xTaskNotifyGive`). `usb_mgr` acts only if `usb_log_port_usbx_quiescent()` is true
  for every port: fault latched and the TX task outside USBX. The TX task clears its
  `in_usbx` flag before it latches the fault and never enters USBX while the fault is latched,
  so both TX tasks stay out of USBX for the whole restart.
- **Teardown** (USB interrupt masked in the NVIC): `ux_device_stack_disconnect()` (deactivates both
  CDC ACM instances, deletes interfaces and endpoints), `_ux_dcd_stm32_uninitialize()`
  (`HAL_PCD_Stop`: interrupts off, pull-up off, peripheral reset; frees the DCD),
  `ux_device_stack_class_unregister()` ×2, `ux_device_stack_uninitialize()` (frees the endpoint
  pool and buffers, **deletes every endpoint transfer semaphore**: the stale semaphore of #2 is
  gone). Pending USB interrupt cleared.
- **Detach:** 500 ms with the pull-up off; the host removes the device and its COM ports.
- **Restart:** `ux_device_stack_initialize()` with the descriptor framework kept from the first
  start (the ST descriptor library has no unregister), two class registrations, forget the old
  instance pointers, unmask the USB interrupt, `ux_dcd_stm32_initialize()` (`HAL_PCD_Start`),
  then clear both faults. The USBX memory pool, the PCD handle and its PMA table are kept.
- **Bounded retries:** 3 attempts per incident, 1 s apart; then `given_up`, every port stays
  latched until MCU reset. State flags make a teardown after a partial failure undo exactly
  what is up.
- **Counters:** debug-port line `usb inc=<incidents> rec=<recoveries> rfail=<failed attempts>
  step=<failed step> last=<USBX status> gaveup=<0|1>`; per port `rec=` in the `log` and `data`
  lines; `usb_mgr` minimum free stack in the `stk` line.
- Only public USBX and ST DCD API (the calls of the generated `app_usbx_device_deinit()` plus
  `ux_device_stack_disconnect()`), no generated-code change, no new allocation.

### Recovery hardware tests: PASSED (2026-12-04)

Debug image `D841F3DE…651665` (recovery firmware), counters from the debug port and the debugger.

| Test | Result |
|---|---|
| Cable (CN13) unplugged about 10 s during transmission on both ports, replugged, **5 consecutive cycles** | `usb inc=5 rec=5 rfail=0 gaveup=0`; per port `to=5 fault=0 rec=5 act=6 deact=5`. After every cycle both COM ports re-enumerated (COM4/COM5), were reopened by the host script and delivered again; the data port resumed with consecutive sequence numbers. |
| Only the debug port stalled (open, never read) for 6 min | No restart: incidents stayed 5; debug port latched (`timeouts` 5 → 6, `fault=true`); data port `seq=580…940`, 361 lines, no gap, never removed. |
| Heartbeat | 97 diagnostic blocks during the cable cycles, all `miss=0 late=0ms`; `t` monotonic (no reset); debugger `missed=0 max_late_ms=0` |
| Resources | FreeRTOS heap `15408/15408` (free/minimum) in every block; USBX pool 5 040 B free before and after the 5 restarts and the stall test (no leak); `g_stack_overflow.count=0` |
| Minimum free stack | heartbeat 576 B, usb_log_tx 1 380 B, usb_data_tx 1 408 B (of 2 048), usb_mgr 520 B of 1 024 (744 before the first restart, unchanged by restarts 2–5) |

Not covered: a host that keeps a port open but stops reading on both ports at the same time
(restart while the cable stays connected); behavior is expected to match the cable case.
