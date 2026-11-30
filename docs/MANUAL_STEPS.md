# Manual configuration steps

Every configuration step not performed by an official ST tool is recorded here:
what was done, why, and how to reapply it.

| Date | Step | Why | Reapply |
|---|---|---|---|
| 2026-11-29 | `git init -b main`; `.gitignore`; baseline commit of reference `NucleoG5_test.ioc2` | Version control required by AGENTS.md; baseline taken before ST installer ran so its output is reviewable | `git clone` |
| 2026-11-29 | `.gitattributes` with `* -text` | Prevent CRLF/LF conversion (global `core.autocrlf=true`) so CubeMX2 regeneration diffs are byte-exact | Committed |
| 2026-11-29 | `CLAUDE.md` created with ST's `hostInstructionUpdate` statement verbatim + `@AGENTS.md` import | `cube agentic-ai setup` asks the host instruction file to carry the routing instruction; it does not write it itself | Committed |
| 2026-11-29 | Removed `machine-catalog.json` written by `cube agentic-ai machine-discovery`; git-ignored | Machine-specific output written into CWD by a read-only command | Ignored |

## Pending decisions

| Item | Status |
|---|---|
| Install VS Code extension `ozzafar.debugmcpextension` (DebugMCP) | Awaiting user approval. Blocks the 4 `cube-agentic-ai-debug-dap` services. |
| Install packs `freertos` 2.2.0 and `usbx` 2.2.0 | Planned for the firmware phase (CubeMX2 `middleware enable-middleware` or `pack-manager install`); licenses to be reviewed and approved then. |
| `NucleoG5_test.ioc2` | Kept as a reference only. Per ST mx2 rule 11, a new project created at this root would conflict, so the next phase must decide: reuse it, or create the new project in a subfolder. |
