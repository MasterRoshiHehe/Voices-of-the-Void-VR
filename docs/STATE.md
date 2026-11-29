# Feature state

One row per feature thread. Update your row when the task ends.

| Feature | Branch | State | Updated | Notes |
|---|---|---|---|---|
| Dev tools integration | feature/tools-integration | PR into dev | 2026-11-29 | docs/TOOLS.md; graphify soft hooks in .claude/settings.json; graphify-out/ gitignored. Open (need user OK): claude-mem has no `claude` CLI on PATH (observations not summarised) and keys memory per folder name, so each clone gets separate memory (fix: `CLAUDE_MEM_PROJECT_NAME_SOURCE=git-remote` in `~/.claude-mem/settings.json`). |
