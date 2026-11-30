# Notice: third-party content and licensing

This repository contains third-party software under the licenses listed below. Each component keeps
its original license file and copyright notices; they must be retained in any copy.

**No license is granted for the project's own content** (`app/`, `tools/`, `main.c`/`main.h` changes,
documentation, configuration). Unless a license is added later, all rights are reserved by the author.

| Path | Component | License |
|---|---|---|
| `stm32g5xx_drivers/` | STM32G5 HAL2/LL drivers 2.0.0 (STMicroelectronics) | BSD-3-Clause — `stm32g5xx_drivers/LICENSE.md` |
| `stm32g5xx_dfp/` | STM32G5 device family pack 2.0.0 (STMicroelectronics) | BSD-3-Clause — `stm32g5xx_dfp/LICENSE.md` |
| `utilities/syscalls/` | Syscalls utility 2.0.2 (STMicroelectronics) | BSD-3-Clause — `utilities/syscalls/LICENSE.md` |
| `arch/cmsis/` | Arm CMSIS 6 | Apache-2.0 — `arch/cmsis/LICENSE.md` |
| `middleware/freertos/` | FreeRTOS kernel 11.3.1 (pack 2.2.0) | MIT — `middleware/freertos/LICENSE.md` |
| `middleware/usbx/` | Eclipse ThreadX USBX 6.5.1 (pack 2.2.0) | MIT — `middleware/usbx/LICENSE.md` |
| `generated/` | STM32CubeMX2 1.2.0 generated code | per `generated/**/mx_*_license.md` (BSD-3-Clause / MIT) |
| `user_modifiable/` | CubeMX2 / DFP startup, system and linker files | BSD-3-Clause (DFP) |
| `misc/STMicroelectronics.*` | Board and part packs (build glue only) | ST Open Platform License Agreement (OPLA) — `misc/…/LICENSE.txt` |
| `.claude/skills/cube-agentic-ai-*`, `.claude/rules/cube-agentic-ai-*` | STM32Cube for Agentic AI connector skills (beta) | **ST SLA0044 Rev 6** (Ultimate Liberty) or **SLA0048 Rev 6** (programmer skills), with listed open-source portions — each skill's `LICENSE.md` |

## Restrictions to observe

- The ST **SLA0044 / SLA0048** material (`.claude/skills`, `.claude/rules`) may be redistributed with its
  notices, but must be used **only with STMicroelectronics devices** (condition 4) and must **not be
  made subject to any open-source license** (condition 5). Therefore this repository must not be given
  a blanket open-source license while it contains these files. Before any public release, either
  exclude them (they can be redeployed with `cube agentic-ai project-deploy-installed`) or license only
  the project's own files explicitly.
- The ST **OPLA** covers reference material (board/part pack data) and must be accepted by users.
- BSD-3-Clause, MIT and Apache-2.0 components require keeping their notices and license texts.

This notice summarizes the license files present in the repository; the license files themselves
prevail. It is not legal advice.
