# Publication audit — 2026-11-30

Scope: the complete Git history (all refs: `main`, tag `v0.1.0`; 10 commits at the time of the audit,
HEAD `42510a0`), before publication to a **private** GitHub repository `STM32G5-Experiments`.
Method: every blob reachable from all refs scanned with pattern rules (read-only script), license
files read, repository metadata inspected.

## 1. Credentials and secrets — none found

No matches in any blob of any commit for: private keys (`BEGIN … PRIVATE KEY`), GitHub tokens
(`ghp_`, `github_pat_`, …), AWS keys, Slack tokens, Google API keys, `sk-`/`sk-ant-` API keys,
bearer authorization headers, or password/secret/api-key/token assignments.
Files that could hold secrets are not tracked: `.claude/settings.local.json` is git-ignored and absent;
`.mcp.json` contains only endpoint URLs (two public ST endpoints, `localhost:3001`, and a local `cube`
command), no credentials.

## 2. Personal and machine-specific information

| Item | Location | Assessment |
|---|---|---|
| Author/committer/tagger identity `Thomas Schaenzler (Home) <schaenzlert@spectrallabs.com>` | metadata of every commit and of tag `v0.1.0` | visible to anyone with repository access; GitHub may reject the push if the account blocks pushes that expose a private email |
| Windows user path `C:\Users\thomas\…` | `docs/environment-validation-2026-11-29.md` | user name and tool locations; low sensitivity |
| Project path `C:\Projects\stm32\nucleo_g5_claude` | `README.md`, validation report | machine-specific; documentation only, the build does not depend on it |
| ST-LINK serial number `0048004C3335511233363834` | `README.md`, validation report | identifies the physical board; low sensitivity |
| `localhost:3001` | `.mcp.json`, docs, an ST skill | DebugMCP loopback endpoint; not a secret |
| Machine-specific tool configuration | `.vscode/settings.json`, `.settings/*.json`, `.cube-ai/services-lock.json` | no absolute user paths (use `${env:CUBE_BUNDLE_PATH}` / bundle names); tool versions pinned per platform — portable |

No employer, customer or confidential project information was found in file content.

## 3. Redistribution

See [NOTICE.md](../NOTICE.md). All vendored components carry permissive licenses (BSD-3-Clause, MIT,
Apache-2.0) or ST licenses that permit redistribution with notices (OPLA, SLA0044, SLA0048).
**Restriction:** the ST agentic-AI skills (SLA0044/SLA0048) must be used only with ST devices and must
not be placed under open-source terms → no blanket open-source license for this repository while they
are included. Acceptable for a private repository. No ST documents (datasheets, manuals) are stored in
the repository; they live in tool caches outside it.

## 4. Size and content

1,781 objects, about 8 MiB compressed (45 MiB of vendored sources uncompressed); largest file 2.4 MiB
(`stm32g5xx_dfp/Include/stm32g564xx.h`). No build outputs, binaries or `*_bckp` files are tracked.

## 5. Release state

Annotated tag `v0.1.0` (by the author, pointing to `42510a0`, "STM32G5 FreeRTOS and USBX baseline -
hardware validation pending"). Hardware validation is pending and the USBX timeout, USB disconnect race
and USB errata 2.18.1 issues are unresolved: [RELEASE_NOTES.md](../RELEASE_NOTES.md),
[KNOWN_ISSUES.md](KNOWN_ISSUES.md).
