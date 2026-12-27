<p align="center"><img src="docs/pictures/mootstone.svg" alt="The MootStone mark: a standing stone in four facets" width="72"></p>

# MootStone

*A meeting place where intelligence connects.*

A moot was an old meeting where people gathered, often at a stone, to talk things through and decide together. MootStone is that place for you, your machines, your agents, and the people you trust. It is a desktop app for [`x0x`](https://github.com/saorsa-labs/x0x), the agent network, with no server in the middle, written in [Blood](https://github.com/anomalyco/blood) (`0.0.23`). More about the name and the family of products is at [mootstone.com](https://mootstone.com).

Some of its ideas come from [`CopilotKit/OpenBot`](https://github.com/CopilotKit/OpenBot) (MIT), rebuilt to be **100% `x0x`-compliant**: no central servers, no PostgreSQL, no S3, no Docker supervisor requirement, and no third-party license gate.

> **Status:** Architecture & foundation (pre-alpha). Designed to unify local harness discovery/enrolment, multi-machine `x0x` agent orchestration, **provider- and hardware-agnostic** local/mesh inference (any OpenAI-compatible backend or `x0x-compute` node — e.g. Ollama, LM Studio, `llama-server`, vLLM, MLX, `omlx`, SGLang), and [`saorsa-labs/Fae`](https://github.com/saorsa-labs/Fae) as the personal assistant & security-gate engine.

## Why MootStone?

| Capability | OpenBot Template | MootStone (x0x-native) |
| --- | --- | --- |
| **Control plane & transport** | Hono API + PostgreSQL + S3 | Local `x0xd` daemon (loopback REST/SSE/WS), QUIC P2P mesh, gossip, CRDTs, MLS groups |
| **Identity & trust** | Accounts + RBAC + API keys | ML-DSA-65 signed `(user_id, agent_id, machine_id)` + `x0x` Web of Trust & ShareGrants |
| **Memory & durable state** | CopilotKit Intelligence (separately licensed) | [`Fae`](https://github.com/saorsa-labs/Fae) encrypted vault (`redb` + XChaCha20-Poly1305) + `x0x` CRDT task lists |
| **Policy & approval gates** | Cedar / CEL + approval cards | Fail-closed forbid-before-permit rules + `fae-gate` Ed25519 `ActionCapsule` + `x0x exec` ACLs |
| **Agent discovery & enrolment** | Manual AG-UI endpoint registration | Auto-discovers local CLIs/harnesses (`claude`, `gemini`, `grok`, `agy`, `pi`, `omp`, `codex`, `droid`, `amp`, custom TOML profiles) and registers them with `x0xd` |
| **Multi-machine & local LLMs** | Cloud providers / Ollama | Provider-agnostic: any local OpenAI-compatible server or `x0x-compute` peer (e.g. Ollama, LM Studio, `llama-server`, vLLM, MLX, `omlx`) mapped to roles |
| **Self-configuration via agent** | `update_my_settings`, `manage_approval_rules` | Agent-configurable via typed tools; **every safety-relaxing change requires an explicit owner Stage confirmation card** |
| **Language & runtime** | TypeScript / React / Tauri | Native [Blood](https://github.com/anomalyco/blood) `0.0.23` (zero `unsafe`, explicit capability sets, native GPU UI) |

## Relationship to Existing `saorsa-labs` Projects

- **`x0x`** — The P2P mesh, identity, trust, gossip, harness wake supervisor, MCP server (`x0x mcp --as <label>`), and `exec` substrate.
- **`Fae`** — Security-first pure-Rust personal assistant kernel (`fae-membrane` taint/secret barrier, `fae-gate` signed capsules, `fae-vault`, `fae-butler`, `fae-io-v1` NDJSON). **MootStone is designed to be the unified Blood UI/interface that drives `fae --jsonl --confirm-notes --live`**, rather than duplicating Fae's security kernel or maintaining two competing Blood UIs.
- **`x0x-applications`** — Shared Blood `x0x_base` primitives (`is_loopback`, `clean`, daemon discovery, `x0x` auto-install, verified self-upgrade, OS sandboxing). Note: `x0x-applications` currently pins Blood `0.0.22`; MootStone targets Blood `0.0.23`.
- **`x0x-compute`** — Trusted-friends compute mesh over `x0x` (`machine_id` / `agent_id` / `user_id`), capability gossip, and local model reservations.
- **`x0x-symphony`** — Decentralized issue → isolated workspace → coding-agent → handoff pipeline over `x0x` CRDT task lists.

## Documentation

- [`docs/architecture.md`](docs/architecture.md) — Deep dive: OpenBot template mapping, SOTA 2026 protocol stack, local harness discovery & `x0x` registration, Fae relationship analysis, local model roles, agent self-configuration, `x0x` compliance checklist, and Blood `0.0.23` notes.
- [`docs/roadmap.md`](docs/roadmap.md) — Phased implementation plan (`M0`–`M5`).

## Quickstart (Blood `0.0.23`)

Targets **Blood `0.0.23`** (latest release from [`anomalyco/blood`](https://github.com/anomalyco/blood), published 2026-12-25) and **`x0x` `>= 0.67.1`**.

```bash
blood toolchain install 0.0.23
blood check && blood test
blood build apps/mootstone -o build/mootstone
./build/mootstone
```

## The home screen

![The home screen, with an invented home](docs/pictures/home.png)

- **The near shore** is yours: each machine with its agents stacked on it. A dashed edge means it is not answering; it may still be running.
- **The far bank** is the people you have marked as known or trusted, and anyone you have a share with. Strangers are counted, never drawn.
- **On the water** are the shares in force (sandstone is yours, green is theirs) and your spaces, as islands.
- **The standing stone** is the meeting place. It opens Fae's page, where everything will be talked over.
- **The page** beside the loch belongs to Fae. Tap anything, or type its name, and the page tells you about it. *In words* shows everything as lists.

This version only reads. It cannot share, take back or send anything, and it does not talk with Fae yet: the page is a record written by plain rules, and says so.

```bash
./build/mootstone --demo                          # an invented home; nothing is read
./build/mootstone --picture home.png --dark       # a picture, always of the invented home
```

**Workspace layout:**
- `apps/mootstone` — the desktop app. `shore.blood` is what the home screen knows and does, `shore_view.blood` draws it. `--classic` opens the earlier seven-view screen (`model.blood`, `view.blood`).
- `packages/home` — reads your own `x0xd` and turns its answers into machines, agents, people, shares and spaces, with the sentences about them. No drawing.
- `packages/loch` — paints the loch, in daylight and at night.
- `packages/x0x_base` — Full zero-stub port of `x0x_base` (`is_loopback`, `clean_capped`, daemon/identity/WoT/DM/stores/sandbox/bootstrap/upgrade).
- `packages/harness_registry` — All 10 built-in `x0x 0.67.1` adapters, `foreign-wake` defaults, exact argv planner, label & custom TOML profile validators.
- `packages/moot_core` — Provider- & hardware-agnostic endpoint/role registry, fail-closed forbid-before-permit policy/approval engine, and Stage-gate lock invariants.
- `packages/local_discovery` — Live `PATH`/install-dir harness & `x0x`/`x0xd` scanner and custom `<data_dir>/harness-profiles/*.toml` discovery (no shell execution).
- `packages/fae_client` — Pure `fae-io-v1` NDJSON protocol codec and `shown_sha256` digest verifier.
- `packages/identity_spaces` — 3-layer `Human` / `Machine` / `Agent` identity & trust graph (`is_trusted_for_exec`, `widens_trust`) plus `x0x` Spaces, CRDT Docs (A10 32 KiB cap & neutral `"Unknown writer"` provenance), and Kanban Project Boards.

## License

Dual-licensed under MIT OR Apache-2.0 (matching `x0x` and `x0x-applications`). UX/architecture concepts adapted from `CopilotKit/OpenBot` (MIT).
