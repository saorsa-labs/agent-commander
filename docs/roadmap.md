# `agent-commander` Roadmap

## M0 — Foundation & Repo Scaffold (Complete)
- GitHub repo `saorsa-labs/agent-commander` + local clone at `~/projects/agent-commander`.
- Pin Blood `0.0.23` toolchain (alongside existing `0.0.22`).
- Document OpenBot template mapping, SOTA 2026 protocol stack, `Fae` integration, and `x0x` compliance contract.

## M1 — Blood `0.0.23` Core & `x0x_base` Client
- Initialize `workspace.blood` pinned to `0.0.23` with minimal capability ceilings (`[.Clock, .Env, .Fs, .Net, .Process, .Random, .Scheduler]`).
- Port / adapt loopback-only `x0xd` client, `is_loopback`, `clean()`, neutral `"Unknown writer"` provenance, `POST /auth/session` WS upgrade, and `x0x` auto-install / verified self-upgrade primitives from `saorsa-labs/x0x-applications/packages/x0x_base` (updated for `0.0.23` namespace rules).
- Headless unit & property tests.

## M2 — Local Machine Discovery & `x0x` Harness Registration
- Auto-discover installed CLIs (`claude`, `gemini`, `grok`, `agy`, `pi`, `omp`, `codex`, `droid`, `amp`, `cursor`/legacy) and custom `<data_dir>/harness-profiles/*.toml`.
- Display verified versions, cross-owner (`foreign-wake`) status, and live wake log (`harness-wakes.jsonl`).
- Dry-run preview → Stage confirmation → `x0x setup` / `x0x harness enrol` / `foreign-wake` / `renew` / `remove` / `veto` / `--integrate`.
- Preserves owner's `foreign-wake` setting across re-enrolment.

## M3 — `Fae` Bridge (`fae-io-v1` NDJSON) & Unified Stage Approvals
- Spawn and supervise `fae --jsonl --confirm-notes --live` as the personal assistant & security-gate backend.
- Native Blood **Glyph / Bar / Stage** UI surfaces inheriting `fae-ui`'s hardened approval invariants (`shown_sha256`, 400 ms keyboard lock, scroll-to-end, no background approval).
- Optional compact menu-bar mode alongside full workspace window.

## M4 — Provider-Agnostic Local Inference & `x0x-compute`
- Discover loopback OpenAI-compatible servers (`Ollama`, `LM Studio`, `llama-server`, `vLLM`, `MLX`, `omlx`, `SGLang`, etc.) and trusted-friends `x0x-compute` peers.
- Generic role assignment UI: bind any registered model/endpoint to `planner`/`reasoner`/`critic`, `executor`/`coder`, `butler`, or `voice`/`omni` roles (e.g. DeepSeek/Qwen on Mac Studio is just one preset, never hardcoded).
- Respect machine role reservations (e.g. `inference` vs `ci-build` vs `general`).
- Deterministic `Plan → Execute → Critique → Gate` state machine with hard step caps.

## M5 — Multi-Machine Fleet, `x0x-symphony` Kanban & Agent Self-Config
- Live multi-machine roster (`machine_id`, `agent_id`, `user_id`), DM/room threads, and `x0x-symphony` CRDT task board.
- Full MCP control-plane server exposing typed `inventory.*`, `harness.*`, `models.*`, `policy.*`, `settings.*`, and `templates.*` tools.
- Cedar-style forbid-before-permit policy editor with `dry-run` testing against recorded actions.
- Signed releases for `macos-aarch64`, `linux-x86_64`, `linux-aarch64`, and `windows-x86_64`.
