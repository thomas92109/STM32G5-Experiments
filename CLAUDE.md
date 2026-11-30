# CLAUDE.md

@AGENTS.md

The project development rules live in `AGENTS.md` (imported above) and are mandatory.

## STM32Cube for Agentic AI (instruction required by ST's installer)

The following statement is the `hostInstructionUpdate` returned by
`cube agentic-ai setup` (installer 1.1.1). Keep it verbatim:

> For any STM32, STM32Cube, or STM32 AI-related request, invoke the cube-agentic-ai-routing skill before planning. Use its generated routing catalog to select the applicable connector skills and MCP servers.

ST-installed artifacts that also apply (do not edit; manage via `cube agentic-ai`):

- `.claude/rules/cube-agentic-ai-mx2-ioc2-guard.md`: never read or edit `.ioc2` directly.
- `.claude/skills/cube-agentic-ai-*`: connector skills (routing catalog in `cube-agentic-ai-routing`).
- `.mcp.json`: MCP servers `cubeprog`, `stm32-sidekick-kb`, `stm32-errata-hunter`, `debugmcp`.

## Claude Code notes

- Shell is Windows PowerShell 7. ST connector skills give one `cube ...` command per call; follow their quoting rules.
- Use `cube cmake` / `cube ninja`, never the bare `cmake` on PATH.
- Program, read or inspect the board only through the `cubeprog` MCP tools, and never connect to,
  reset, halt, debug or program the target without explicit authorization in the current session
  (AGENTS.md §5). Probe enumeration (`list_stm32_devices`) is allowed.
