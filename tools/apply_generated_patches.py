#!/usr/bin/env python3
"""Deterministic, idempotent post-generation patches for CubeMX2-generated files.

Policy: AGENTS.md section 2 ("Approved generated-code exceptions"). A patch may
only forward a generated callback to user-owned code in app/. Each patch pins the
SHA-256 of the pristine generated file and of the patched result:

  pristine hash  -> apply the edits, verify the result hash, write the file
  patched hash   -> already applied, nothing to do (idempotent)
  anything else  -> FAIL (exit 2): CubeMX2 generated different content; review the
                    new file, then re-baseline the patch (see --show-hashes)

Usage (from the workspace root, after every generation; tools/regenerate.ps1 does it):
  python -I tools/apply_generated_patches.py            apply / verify
  python -I tools/apply_generated_patches.py --check    verify only (exit 1 if not applied)
  python -I tools/apply_generated_patches.py --show-hashes
"""
import hashlib
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent

# The former "usb-log-cdc-forward" patch (generated mx_usbx_device_cdc_acm.c, pristine
# sha256 6dd57a11...c70c) was retired on 2026-12-03: the USBX device initialization is now
# app-owned (app/Src/usb_device.c, CubeMX2 USBX usbx_device_generate_init_code = false) and
# registers its own CDC ACM callbacks, so the generated callbacks are unused and stay pristine.
PATCHES = [
    {
        "id": "freertos-stack-overflow-forward",
        "file": "generated/middleware/mx_freertos_app.c",
        "reason": "CubeMX2 1.2.0 generates vApplicationStackOverflowHook() as a non-weak infinite "
                  "loop when check_for_stack_overflow = 2 (no setting suppresses it); forward it to "
                  "app_stack_overflow_hook() in app/Src/app_rtos_hooks.c (approved 2026-12-03).",
        "pristine_sha256": "4492113fed103ba75cdde1946820abc5df0826a99b41f3fcacb6d5d4f26a654b",
        "patched_sha256": "36001261f2a65fdbb2dc651d8c9870f77164837aa7d211b4947faf68e3ce2fdd",
        "edits": [
            (
                '#include "mx_freertos_app.h"\n',
                '#include "mx_freertos_app.h"\n'
                '#include "app_rtos_hooks.h" /* PATCH freertos-stack-overflow-forward: see tools/apply_generated_patches.py */\n',
            ),
            (
                "  ( void ) xTask;\n"
                "  ( void ) pcTaskName;\n"
                "\n"
                "  for( ;; );\n",
                "  app_stack_overflow_hook(xTask, pcTaskName); /* PATCH freertos-stack-overflow-forward */\n",
            ),
        ],
    },
]


# Hand edits in CubeMX2 "RTE" / "project_file" files, and generated settings the application
# depends on. CubeMX2 keeps a hand-edited file only while its generated content is unchanged;
# otherwise it overwrites it (keeping <file>_bckp). These checks make a silent loss or a changed
# configuration visible (exit 2). Documented in docs/MANUAL_STEPS.md.
REQUIRED_CONTENT = [
    {
        "id": "newlib-heap-size",
        "file": "user_modifiable/Device/STM32G564RET3/stm32g564xe_flash.ld",
        "text": "HEAP_SIZE = 0x1000;",
        "reason": "newlib heap for printf float formatting (_dtoa_r), docs/KNOWN_ISSUES.md #6",
    },
    {
        "id": "printf-float-link",
        "file": "CMakeLists.txt",
        "text": '"SHELL:-u _printf_float"',
        "reason": "links newlib-nano float formatting (user stub)",
    },
    {
        "id": "app-sources",
        "file": "CMakeLists.txt",
        "text": "app/Src/usb_log.c",
        "reason": "application sources in the target_sources user stub",
    },
    {
        "id": "app-rtos-hooks-source",
        "file": "CMakeLists.txt",
        "text": "app/Src/app_rtos_hooks.c",
        "reason": "user implementation of the FreeRTOS stack-overflow hook",
    },
    {
        "id": "app-usb-device-source",
        "file": "CMakeLists.txt",
        "text": "app/Src/usb_device.c",
        "reason": "app-owned USBX device initialization (two CDC ACM ports)",
    },
    {
        "id": "app-adc-telemetry-source",
        "file": "CMakeLists.txt",
        "text": "app/Src/adc_telemetry.c",
        "reason": "ADC1/DTS telemetry module (CSV on the data CDC ACM port)",
    },
    {
        "id": "app-usb-identity-source",
        "file": "CMakeLists.txt",
        "text": "app/Src/usb_identity.c",
        "reason": "USB serial number from the MCU UID and the USBX string framework",
    },
    {
        "id": "pma-bdt-reservation",
        "file": "generated/hal/mx_usb_drd_fs.c",
        "text": "HAL_PCD_PMAConfig(&hUSB_DRD_FS_PCD, 0x7, HAL_PCD_SNG_BUF, 0x20);",
        "reason": "CubeMX2 pma_settings[0] = EP7 OUT, 32 B: reserves PMA 0x20-0x3F for the buffer "
                  "descriptor table of EP4..EP7 (EP4 is used by the second CDC ACM port); every real "
                  "buffer must start at 0x40 or above (docs/MANUAL_STEPS.md)",
    },
]


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def apply_edits(text: str, edits) -> str:
    for old, new in edits:
        count = text.count(old)
        if count != 1:
            raise ValueError(f"edit anchor found {count} times (expected exactly 1): {old.splitlines()[0]!r}")
        text = text.replace(old, new)
    return text


def main(argv) -> int:
    check_only = "--check" in argv
    show = "--show-hashes" in argv
    failures = 0
    pending = 0

    for patch in PATCHES:
        path = ROOT / patch["file"]
        if not path.is_file():
            print(f"FAIL  {patch['id']}: {patch['file']} not found")
            failures += 1
            continue
        data = path.read_bytes()
        current = sha256(data)

        if show:
            print(f"{patch['id']}: current  {current}")
            try:
                patched = apply_edits(data.decode("utf-8"), patch["edits"]).encode("utf-8")
                print(f"{patch['id']}: patched  {sha256(patched)} (if current is the pristine file)")
            except ValueError as exc:
                print(f"{patch['id']}: edits do not apply to the current file: {exc}")
            continue

        if not patch["patched_sha256"]:
            print(f"FAIL  {patch['id']}: patched_sha256 not set (run --show-hashes)")
            failures += 1
            continue

        if current == patch["patched_sha256"]:
            print(f"OK    {patch['id']}: already applied ({patch['file']})")
            continue

        if current != patch["pristine_sha256"]:
            print(f"FAIL  {patch['id']}: unexpected content in {patch['file']}")
            print(f"      sha256 {current}")
            print("      CubeMX2 generated a different file. Review it, check whether the patch is")
            print("      still needed (an official extension point removes it), then re-baseline")
            print("      pristine_sha256/patched_sha256 with --show-hashes.")
            failures += 1
            continue

        if check_only:
            print(f"MISS  {patch['id']}: not applied ({patch['file']} is pristine)")
            pending += 1
            continue

        patched = apply_edits(data.decode("utf-8"), patch["edits"]).encode("utf-8")
        if sha256(patched) != patch["patched_sha256"]:
            print(f"FAIL  {patch['id']}: patched result hash mismatch; file left untouched")
            failures += 1
            continue
        path.write_bytes(patched)
        print(f"PATCH {patch['id']}: applied to {patch['file']}")

    if not show:
        for req in REQUIRED_CONTENT:
            path = ROOT / req["file"]
            if path.is_file() and req["text"] in path.read_text(encoding="utf-8"):
                print(f"OK    {req['id']}: present in {req['file']}")
            else:
                print(f"FAIL  {req['id']}: '{req['text']}' missing in {req['file']}")
                print(f"      ({req['reason']}). CubeMX2 probably regenerated the file; restore the")
                print("      edit from the *_bckp copy or Git history, then re-run.")
                failures += 1

    if failures:
        return 2
    if pending:
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
