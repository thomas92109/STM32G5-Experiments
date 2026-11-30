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

PATCHES = [
    {
        "id": "usb-log-cdc-forward",
        "file": "generated/middleware/mx_usbx_device_cdc_acm.c",
        "reason": "CubeMX2 1.2.0 generates usbd_cdc_acm_activate/deactivate as non-weak "
                  "stubs; forward them to app/Src/usb_log.c (approved 2026-11-30).",
        "pristine_sha256": "6dd57a113b7536d5ecbe2c82ae32d753ebdc0445a51ec691c8c27078f21ac70c",
        "patched_sha256": "4af216f6e41299b5f6fd1fb97ff04d92b77855d7ed0795b813e476f363fdfb73",
        "edits": [
            (
                '#include "mx_usbx_device_cdc_acm.h"\n',
                '#include "mx_usbx_device_cdc_acm.h"\n'
                '#include "usb_log_cdc_hooks.h" /* PATCH usb-log-cdc-forward: see tools/apply_generated_patches.py */\n',
            ),
            (
                "VOID usbd_cdc_acm_activate(VOID *cdc_acm_instance)\n"
                "{\n"
                "  UX_PARAMETER_NOT_USED(cdc_acm_instance);\n",
                "VOID usbd_cdc_acm_activate(VOID *cdc_acm_instance)\n"
                "{\n"
                "  usb_log_cdc_activated(cdc_acm_instance); /* PATCH usb-log-cdc-forward */\n",
            ),
            (
                "VOID usbd_cdc_acm_deactivate(VOID *cdc_acm_instance)\n"
                "{\n"
                "  UX_PARAMETER_NOT_USED(cdc_acm_instance);\n",
                "VOID usbd_cdc_acm_deactivate(VOID *cdc_acm_instance)\n"
                "{\n"
                "  usb_log_cdc_deactivated(cdc_acm_instance); /* PATCH usb-log-cdc-forward */\n",
            ),
        ],
    },
]


# Hand edits in CubeMX2 "RTE" / "project_file" files. CubeMX2 keeps a hand-edited file only
# while its generated content is unchanged; otherwise it overwrites it (keeping <file>_bckp).
# These checks make such a silent loss visible (exit 2). Documented in docs/MANUAL_STEPS.md.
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
