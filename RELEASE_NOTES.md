# Release notes

## v0.1.0 — initial reproducible firmware baseline (2026-11-30)

> **Hardware validation is pending.** This firmware has been configured, generated and built, but it
> has **never been programmed onto or run on the NUCLEO-G564RE**. None of the behaviour below has
> been verified on hardware. Three production-blocking issues remain **unresolved** (see below).
> This release is an experimental reference baseline, not production firmware.

### Contents

- STM32CubeMX2 1.2.0 project `nucleo_g564re.ioc2` for NUCLEO-G564RE (STM32G564RET3), HAL2 2.0.0.
- SYSCLK 280 MHz (HSI → PLL1); USB clock HSI48 trimmed by CRS on the USB SOF.
- FreeRTOS 11.3.1 (pack 2.2.0), USBX 6.5.1 (pack 2.2.0) in FreeRTOS mode, USB FS device CDC ACM.
- Application (`app/`): asynchronous USB debug logging (static 32 × 128 B queue, low-priority TX task,
  100 ms write timeout, DTR gating, counters, latched fault after a write timeout), USB-independent
  heartbeat (LED 1 Hz, diagnostics every 5 s), CRS start-up, `printf` float formatting.
- Debug and release CMake/GCC builds with ST's bundled tools: 0 warnings.
- Reproducibility: regeneration with `tools/regenerate.ps1` (CubeMX2 + approved generated-file patch
  + hand-edit checks) reproduces bit-identical debug and release ELF files.

| Build | Flash | RAM (static) |
|---|---|---|
| debug (`-O0`) | 74.2 KiB (14.5 %) | 59.8 KiB (53.4 %) |
| release (`-Os`) | 45.3 KiB (8.9 %) | 59.8 KiB (53.3 %) |

### Unresolved issues (production blockers, details in [docs/KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md))

1. **USBX write timeout cannot be recovered** (KNOWN_ISSUES #2). After a CDC ACM write timeout the
   STM32 USBX device controller does not abort the transfer and later signals its semaphore with no
   waiter (upstream eclipse-threadx/usbx#165, unfixed). Workaround: USB logging latches a fault and
   stays disabled until MCU reset.
2. **USB disconnect race** (KNOWN_ISSUES #1). A bus reset/disconnect interrupt between the device-state
   check and the endpoint access inside `ux_device_class_cdc_acm_write()` can dereference a NULL
   endpoint (HardFault). Partially mitigated in application code; the window inside USBX remains.
3. **USB errata ES0656 §2.18.1** (KNOWN_ISSUES #4). The HAL2 delay before reading received USB data
   is ≈ 0.3 µs in this build versus the required 800 ns; the remaining margin is unverified.

Further open items: board manual UM3659 not retrieved (VCP solder bridges, Type-C CC/VBUS, HSE fit
unverified); host-halted endpoint wait without timeout; newlib float formatting heap sizing
(see KNOWN_ISSUES #3, #5, #6).

### Next steps

Hardware acceptance tests in [docs/usb-transmission-architecture.md §4](docs/usb-transmission-architecture.md)
(enumeration, USB stall with heartbeat timing, repeated disconnect/reconnect, queue overflow, CRS
lock, errata cycle measurement, float formatting), each requiring explicit authorization to connect
to and program the board (AGENTS.md §5).
