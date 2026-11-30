# Dev tools

Tools live in `F:\Moddings\Claude Tools` (upstream clones, nothing of ours committed there) and are installed
for the user's Claude Code on this PC. Checked 2026-11-29. Rules below are binding for every thread.

| Tool | Version | What it does for this project | Who runs it |
|---|---|---|---|
| graphify | 0.9.121 | Code graph of the repo and of the game dumps: find code by query instead of grepping | every thread |
| SkillSpector | 2.13.7 | Static security scan of a skill/plugin before it is added | thread adding a skill/plugin |
| ponytail | 5.3.3 | Claude Code plugin (global): "smallest complete change" coding style, always on | automatic |
| claude-mem | 17.0.2 | Claude Code plugin (global): records sessions, injects past context, `mem-search` | automatic |
| agent-reach | 1.6.1 | Read-only fetch of GitHub, YouTube subtitles, web pages etc. when built-in fetch fails | on demand |
| awesome-free-llm-apis | list | Reference list of free LLM APIs | reference only |

PATH: uv tools are in `%USERPROFILE%\.local\bin` (on the user PATH). If `graphify` or `agent-reach` is not
found in an old shell, add it for that shell: `$env:Path += ";$env:USERPROFILE\.local\bin"`.

## Merges and builds without a prompt: scripts\ship.ps1

Claude Code auto mode drops wildcard allow rules for interpreters (`powershell ... :*`), so
`git-feature.ps1 merge -Branch <x>` and `build-controls.ps1` always hit the safety check. Use the
fixed command instead; it has an exact allow rule in `.claude\settings.local.json`:

1. Write `ship-request.txt` in the repo root (gitignored), one step per line:
   `commit feature/<topic> | <message> | <path1>,<path2>`, `merge feature/<topic>`, `sync`, `status`,
   `build`, `build notest`. Branches must be `feature/...` or `fix/...`. All git steps push.
2. Run exactly `powershell -ExecutionPolicy Bypass -File scripts\ship.ps1` from the repo root
   (no `cd /d ... &&`, no extra arguments, or the exact rule won't match).

Steps run in order, stop at the first failure, and the request is moved to `ship-request.last.txt`.

## graphify

Two graphs:

- **Repo graph** `graphify-out/graph.json` (gitignored, about 2.1k nodes). A fresh clone has none: build it
  first, from the clone root: `graphify update .` (AST only, no LLM, about 10 s). Rebuild after big merges
  or code changes (`graphify update .`). Never commit `graphify-out/`.
- **Game graph** `F:\Moddings\VOTV\Claude\dumps\graph_src\graphify-out\graph.json` (about 160k nodes, decompiled
  Blueprints + SDK headers; see `dumps\INDEX.md`). Never copy it into a clone or commit it.

Use (before reading many files):

```
graphify query "how is the flashlight holstered" --budget 1500
graphify explain "VotvControls"
graphify path "update_holster()" "attach_light()"
graphify query "flashlightStateChanged" --graph F:\Moddings\VOTV\Claude\dumps\graph_src\graphify-out\graph.json
```

- Game graph names are ambiguous; use the node id it lists (`blueprints_<path>_<class>_<function>`, lowercase).
- The graph finds code; it does not replace reading it. Read the real files (DECOMPILE rule) before changing anything.
- `.claude/settings.json` has graphify's soft hooks (`graphify hook-guard`): before Read/Grep/Glob/search-style
  Bash they may nudge toward the graph (max 5 per session). They never block and fail open. Do not install
  `--strict`. `CLAUDE.md` holds graphify's query-first rules.
- Do not run `/graphify` semantic extraction or `graphify extract` with an LLM backend on the repo or dumps: it
  sends file contents to an LLM and the dumps are the game's code. Code-only `graphify update` is enough.

## SkillSpector

Before adding any skill, plugin, hook or MCP server (repo `.claude/` or user-level), scan it:

```
& "F:\Moddings\Claude Tools\SkillSpector\.venv\Scripts\skillspector.exe" scan <dir> --no-llm --recursive
```

- Always `--no-llm` (no key, nothing leaves the PC). For a report file, redirect stdout:
  `... --format json > <scratch>\report.json` (`--output` refuses some paths).
- The score is pattern-based and very noisy on large plugins (graphify skill 98/100, ponytail 100/100, both
  false positives on review). Do not act on the score: read every CRITICAL/HIGH finding's file and line, and
  only add the skill if each one is explained. Write the verdict in the PR.
- 2026-11-29 review (all installed items): graphify skill, ponytail 5.3.3, agent-reach skill, repo skills:
  no real issue (findings were safety text, test fixtures, a benchmark calling api.anthropic.com with the
  user's own key, regex `exec`). claude-mem 17.0.2 skills: CRITICAL hits in owner-goals, request-progress and
  mode-creator are calls to the local worker (127.0.0.1), secret-redaction regexes and an opt-in Telegram
  config (no token set): no real issue. Its hooks/worker are minified bundles a static scan cannot judge; it
  is trusted on settings instead (local provider, cloud sync off, telemetry off). Note
  `CLAUDE_MEM_AUTO_UPDATE=true`: new versions install without a scan.

## ponytail

Global plugin, always active (SessionStart hook). Nothing to do. `/ponytail-review` reviews a diff,
`/ponytail-debt` lists `shortcut:` comments. Turn off for a session with "normal mode". Project rules
(AGENTS.md, coordinator rules) win over ponytail where they differ, for example docs/STATE.md updates and the
mod-menu submenu are always required.

## claude-mem

Global plugin; worker on `http://127.0.0.1:37722`, local only, cloud sync off. Hooks record each session;
memory is injected from the second session in a project. Use the `mem-search` skill (search, timeline,
get_observations) for "did we already solve this?". It is a helper, not the record: decisions still go in
versioned files (AGENTS.md rule).

- Do not choose onboarding options, accounts, Pro trial, cloud sync or integrations for the user.
- Never save keys, the user's voice transcripts or game code into memory.
- Known gaps (2026-11-29): the worker reports `claude_cli setup_required` (no `claude` CLI on PATH), so
  observations are not summarised; memory is keyed by folder name (`CLAUDE_MEM_PROJECT_NAME_SOURCE=path`), so
  each fresh clone (`clones\<feature>`) gets its own memory. Fixes need the user's OK: see STATE.md.

## agent-reach

Read-only. Use only when the built-in WebFetch/WebSearch fails or cannot get the content (YouTube subtitles,
GitHub issues with comments). Enabled channels: github, youtube, bilibili, v2ex, web. Others (reddit, twitter...)
need `agent-reach add <channel>` and often a login: ask the user first, never log in for them.

```
agent-reach doctor
agent-reach check youtube
```

Skill: `agent-reach` (user-level). It never posts, comments or likes.

## awesome-free-llm-apis

`F:\Moddings\Claude Tools\awesome-free-llm-apis\README.md` / `data.json`: list of free LLM providers, for any
future LLM feature. Reference only. Keys stay in the user's local env; never in the repo, logs or memory.
